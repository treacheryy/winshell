#include "network.h"

#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <wlanapi.h>

template <class T>
struct Wlan {
    T* data = nullptr;
    ~Wlan() {
        if (data) WlanFreeMemory(data);
    }
    T* operator->() const { return data; }
};

static Network* made = nullptr;

Network::Network() {
    made = this;
    m_later.setSingleShot(true);
    m_later.setInterval(150);
    connect(&m_later, &QTimer::timeout, this, &Network::read);

    DWORD version = 0;
    if (!WlanOpenHandle(2, nullptr, &version, &m_wlan)) {
        WlanRegisterNotification(m_wlan, WLAN_NOTIFICATION_SOURCE_ACM | WLAN_NOTIFICATION_SOURCE_MSM, true, [](PWLAN_NOTIFICATION_DATA note, void*) {
            QString reason;
            if (note->NotificationSource == WLAN_NOTIFICATION_SOURCE_ACM && note->NotificationCode == wlan_notification_acm_connection_attempt_fail && note->pData) {
                wchar_t text[256] = L"";
                WlanReasonCodeToString(static_cast<WLAN_CONNECTION_NOTIFICATION_DATA*>(note->pData)->wlanReasonCode, 256, text, nullptr);
                reason = QString::fromWCharArray(text);
            }
            queue(made, [reason] {
                if (!reason.isEmpty()) made->failed(reason);
                made->m_later.start();
            });
        }, nullptr, nullptr, nullptr);
    }
    HANDLE changes = nullptr;
    NotifyNetworkConnectivityHintChange([](void*, NL_NETWORK_CONNECTIVITY_HINT) { queue(made, [] { made->m_later.start(); }); }, nullptr, false, &changes);
    NotifyIpInterfaceChange(AF_UNSPEC, [](void*, PMIB_IPINTERFACE_ROW, MIB_NOTIFICATION_TYPE) { queue(made, [] { made->m_later.start(); }); }, nullptr, false, &changes);
    read();
}

void Network::read() {
    Now now;
    NL_NETWORK_CONNECTIVITY_HINT hint{};
    now.online = !GetNetworkConnectivityHint(&hint) && hint.ConnectivityLevel == NetworkConnectivityLevelHintInternetAccess;

    // The adapter that would be used to reach a public address. Nothing is sent.
    sockaddr_in far_away{.sin_family = AF_INET};
    far_away.sin_addr.s_addr = 0x08080808;
    DWORD index = 0;
    ULONG size = 32 << 10;
    std::vector<char> buffer(size);
    auto* list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
    constexpr ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG result = GetAdaptersAddresses(AF_INET, flags, nullptr, list, &size);
    if (result == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(size);
        list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
        result = GetAdaptersAddresses(AF_INET, flags, nullptr, list, &size);
    }
    if (!result && !GetBestInterfaceEx(reinterpret_cast<sockaddr*>(&far_away), &index)) {
        for (const auto* a = list; a; a = a->Next) {
            if (a->IfIndex != index) continue;
            now.type = a->IfType == IF_TYPE_IEEE80211 ? Wifi : a->IfType == IF_TYPE_ETHERNET_CSMACD ? Ethernet : Other;
            now.name = QString::fromWCharArray(a->FriendlyName);
            if (a->FirstUnicastAddress) {
                const auto* ip = reinterpret_cast<sockaddr_in*>(a->FirstUnicastAddress->Address.lpSockaddr);
                const quint32 bits = ntohl(ip->sin_addr.s_addr);
                now.address = QStringLiteral("%1.%2.%3.%4").arg(bits >> 24).arg(bits >> 16 & 255).arg(bits >> 8 & 255).arg(bits & 255);
            }
        }
    }

    QList<WifiNetwork::Data> found;
    Wlan<WLAN_INTERFACE_INFO_LIST> adapters;
    if (m_wlan && !WlanEnumInterfaces(m_wlan, nullptr, &adapters.data) && adapters->dwNumberOfItems) {
        now.wifi = true;
        m_adapter = adapters->InterfaceInfo[0].InterfaceGuid;
        DWORD bytes = 0;
        Wlan<WLAN_RADIO_STATE> radio;
        if (!WlanQueryInterface(m_wlan, &m_adapter, wlan_intf_opcode_radio_state, nullptr, &bytes, reinterpret_cast<void**>(&radio.data), nullptr))
            for (DWORD i = 0; i < radio->dwNumberOfPhys; i++) now.enabled |= radio->PhyRadioState[i].dot11SoftwareRadioState == dot11_radio_state_on && radio->PhyRadioState[i].dot11HardwareRadioState == dot11_radio_state_on;
        Wlan<WLAN_AVAILABLE_NETWORK_LIST> networks;
        if (const DWORD error = WlanGetAvailableNetworkList(m_wlan, &m_adapter, 0, nullptr, &networks.data); error == ERROR_ACCESS_DENIED) {
            static bool said = false;
            if (!std::exchange(said, true)) qWarning() << "Windows only lists Wi-Fi networks with location access. Settings, Privacy, Location";
        } else if (!error) {
            for (DWORD i = 0; i < networks->dwNumberOfItems; i++) {
                const auto& n = networks->Network[i];
                WifiNetwork::Data data;
                data.ssid = QByteArray(reinterpret_cast<const char*>(n.dot11Ssid.ucSSID), n.dot11Ssid.uSSIDLength);
                data.name = QString::fromUtf8(data.ssid);
                data.signal = n.wlanSignalQuality / 100.0;
                data.secure = n.bSecurityEnabled;
                data.known = n.dwFlags & WLAN_AVAILABLE_NETWORK_HAS_PROFILE;
                data.connected = n.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED;
                data.wpa3 = n.dot11DefaultAuthAlgorithm == DOT11_AUTH_ALGO_WPA3_SAE;
                if (data.name.isEmpty()) continue;
                // Listed once more for each profile.
                const auto same = std::find_if(found.begin(), found.end(), [&](const auto& f) { return f.ssid == data.ssid; });
                if (same == found.end()) found.append(data);
                else {
                    same->known |= data.known;
                    same->connected |= data.connected;
                    same->signal = qMax(same->signal, data.signal);
                }
            }
        }
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return std::pair(a.connected, a.signal) > std::pair(b.connected, b.signal); });
    const QList<QObject*> old = m_model.values();
    QList<QObject*> next;
    for (const WifiNetwork::Data& data : std::as_const(found)) {
        WifiNetwork* network = nullptr;
        for (QObject* o : old)
            if (static_cast<WifiNetwork*>(o)->data().ssid == data.ssid) network = static_cast<WifiNetwork*>(o);
        if (network) network->update(data);
        else network = new WifiNetwork(data, this);
        next.append(network);
        if (!data.connected) continue;
        now.signal = data.signal;
        if (now.type == Wifi) now.name = data.name;
    }
    m_model.sync(next);
    for (QObject* o : old)
        if (!next.contains(o)) o->deleteLater();
    if (now == m_now) return;
    m_now = now;
    Q_EMIT changed();
}

void Network::setWifiEnabled(bool on) {
    WLAN_PHY_RADIO_STATE state{.dwPhyIndex = 0, .dot11SoftwareRadioState = on ? dot11_radio_state_on : dot11_radio_state_off};
    if (const DWORD error = WlanSetInterface(m_wlan, &m_adapter, wlan_intf_opcode_radio_state, sizeof state, &state, nullptr)) qWarning().noquote() << "Could not switch Wi-Fi:" << errorText(HRESULT_FROM_WIN32(error));
    m_later.start();
}

void Network::scan() {
    if (m_now.wifi) WlanScan(m_wlan, &m_adapter, nullptr, nullptr, nullptr);
}

void Network::failed(const QString& reason) {
    if (m_connecting) Q_EMIT m_connecting->connectionFailed(reason);
    m_connecting = nullptr;
}

// WifiNetwork

void WifiNetwork::update(const Data& data) {
    if (data == m_data) return;
    m_data = data;
    Q_EMIT changed();
}

void WifiNetwork::connect(const QString& password) {
    Network* all = Network::instance();
    const std::wstring name = m_data.name.toStdWString();
    if (!password.isEmpty() || !m_data.known) {
        const QString security = !m_data.secure ? QStringLiteral("<authEncryption><authentication>open</authentication><encryption>none</encryption><useOneX>false</useOneX></authEncryption>")
            : QStringLiteral("<authEncryption><authentication>%1</authentication><encryption>AES</encryption><useOneX>false</useOneX></authEncryption>"
                             "<sharedKey><keyType>passPhrase</keyType><protected>false</protected><keyMaterial>%2</keyMaterial></sharedKey>").arg(m_data.wpa3 ? QStringLiteral("WPA3SAE") : QStringLiteral("WPA2PSK"), password.toHtmlEscaped());
        const QString profile = QStringLiteral("<?xml version=\"1.0\"?><WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\"><name>%1</name><SSIDConfig><SSID><hex>%2</hex></SSID></SSIDConfig>"
                                               "<connectionType>ESS</connectionType><connectionMode>auto</connectionMode><MSM><security>%3</security></MSM></WLANProfile>").arg(m_data.name.toHtmlEscaped(), QString::fromLatin1(m_data.ssid.toHex()), security);
        DWORD reason = 0;
        if (WlanSetProfile(all->m_wlan, &all->m_adapter, 0, profile.toStdWString().c_str(), nullptr, true, nullptr, &reason)) {
            wchar_t text[256] = L"";
            WlanReasonCodeToString(reason, 256, text, nullptr);
            Q_EMIT connectionFailed(QString::fromWCharArray(text));
            return;
        }
    }
    all->m_connecting = this;
    WLAN_CONNECTION_PARAMETERS how{.wlanConnectionMode = wlan_connection_mode_profile, .strProfile = name.c_str(), .dot11BssType = dot11_BSS_type_infrastructure};
    if (const DWORD error = WlanConnect(all->m_wlan, &all->m_adapter, &how, nullptr)) all->failed(errorText(HRESULT_FROM_WIN32(error)));
}

void WifiNetwork::disconnect() {
    Network* all = Network::instance();
    if (m_data.connected) WlanDisconnect(all->m_wlan, &all->m_adapter, nullptr);
}

void WifiNetwork::forget() {
    Network* all = Network::instance();
    WlanDeleteProfile(all->m_wlan, &all->m_adapter, m_data.name.toStdWString().c_str(), nullptr);
    all->m_later.start();
}
