#include "bluetooth.h"

#include <initguid.h>
#include <cfgmgr32.h>
#include <devicetopology.h>
#include <ks.h>
#include <ksmedia.h>
#include <mmdeviceapi.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.Radios.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;
using namespace winrt::Windows::Devices::Enumeration;
using namespace winrt::Windows::Devices::Radios;

struct BluetoothWatch {
    DeviceWatcher watcher{nullptr};
    DeviceWatcher::Added_revoker added;
    DeviceWatcher::Updated_revoker updated;
    DeviceWatcher::Removed_revoker removed;
    ~BluetoothWatch() {
        try {
            if (watcher) watcher.Stop();
        } catch (const winrt::hresult_error&) {
        }
    }
};

static QString text(const winrt::hstring& from) {
    return QString::fromWCharArray(from.c_str(), qsizetype(from.size()));
}

template <class F>
static void background(F work) {
    QThreadPool::globalInstance()->start([work = std::move(work)]() mutable {
        needCom();
        try {
            work();
        } catch (const winrt::hresult_error& error) {
            qWarning().noquote() << "Bluetooth:" << text(error.message());
        }
    });
}

static Radio adapter{nullptr};

Bluetooth::Bluetooth() {
    m_later.setSingleShot(true);
    m_later.setInterval(100);
    connect(&m_later, &QTimer::timeout, this, &Bluetooth::publish);
    // Windows doesn't tell when a battery drains.
    connect(&m_batteries, &QTimer::timeout, this, &Bluetooth::publish);
    m_batteries.start(60000);
    background([this] {
        for (const Radio& radio : Radio::GetRadiosAsync().get()) {
            if (radio.Kind() != RadioKind::Bluetooth) continue;
            adapter = radio;
            const auto tell = [this] { queue(this, [this, on = adapter.State() == RadioState::On] { this->radio(true, on); }); };
            radio.StateChanged([tell](auto&&...) { tell(); });
            tell();
            return;
        }
    });
    watch();
}

void Bluetooth::radio(bool available, bool enabled) {
    m_available = available;
    m_enabled = enabled;
    Q_EMIT changed();
}

void Bluetooth::setEnabled(bool on) {
    if (!m_available) return;
    background([on] {
        Radio::RequestAccessAsync().get();
        if (adapter.SetStateAsync(on ? RadioState::On : RadioState::Off).get() != RadioAccessStatus::Allowed) qWarning() << "Windows does not let programs switch Bluetooth. Settings, Privacy, Radios";
    });
}

void Bluetooth::setDiscovering(bool on) {
    if (on == m_discovering) return;
    m_discovering = on;
    watch();
    Q_EMIT changed();
}

static const wchar_t* const WANTED[] = {L"System.Devices.Aep.DeviceAddress", L"System.Devices.Aep.IsConnected", L"System.Devices.Aep.IsPaired"};

void Bluetooth::watch() {
    m_found.clear();
    m_later.start();
    // Classic and low energy
    winrt::hstring query = LR"((System.Devices.Aep.ProtocolId:="{e0cbf06c-cd8b-4647-bb8a-263b43f0f974}" OR System.Devices.Aep.ProtocolId:="{bb7bb05e-5972-42b5-94fc-76eaa7084d49}"))";
    if (!m_discovering) query = query + L" AND System.Devices.Aep.IsPaired:=System.StructuredQueryType.Boolean#True";
    auto next = std::make_shared<BluetoothWatch>();
    const auto take = [this](const winrt::hstring& id, const winrt::hstring& name, const auto& properties) {
        const auto flag = [&](const wchar_t* key) -> std::optional<bool> {
            const auto value = properties.TryLookup(key);
            return value ? std::optional(winrt::unbox_value_or<bool>(value, false)) : std::nullopt;
        };
        const auto address = properties.TryLookup(WANTED[0]);
        queue(this, [this, id = text(id), name = text(name), address = address ? text(winrt::unbox_value_or<winrt::hstring>(address, L"")) : QString(), connected = flag(WANTED[1]), paired = flag(WANTED[2])] {
            BluetoothDevice::Data& data = m_found[id];
            data.id = id;
            if (!name.isEmpty()) data.name = name;
            if (!address.isEmpty()) data.address = address;
            if (connected) data.connected = *connected;
            if (paired) data.paired = *paired;
            m_later.start();
        });
    };
    try {
        next->watcher = DeviceInformation::CreateWatcher(query, winrt::single_threaded_vector<winrt::hstring>({WANTED[0], WANTED[1], WANTED[2]}), DeviceInformationKind::AssociationEndpoint);
        next->added = next->watcher.Added(winrt::auto_revoke, [take](auto&&, const DeviceInformation& d) { take(d.Id(), d.Name(), d.Properties()); });
        next->updated = next->watcher.Updated(winrt::auto_revoke, [take](auto&&, const DeviceInformationUpdate& d) { take(d.Id(), {}, d.Properties()); });
        next->removed = next->watcher.Removed(winrt::auto_revoke, [this](auto&&, const DeviceInformationUpdate& d) {
            queue(this, [this, id = text(d.Id())] {
                m_found.remove(id);
                m_later.start();
            });
        });
        next->watcher.Start();
    } catch (const winrt::hresult_error& error) {
        qWarning().noquote() << "Bluetooth:" << text(error.message());
    }
    m_watch = next;
}

/// By address. The driver of the device knows.
static QHash<QString, int> batteries() {
    static constexpr DEVPROPKEY level{{0x104EA319, 0x6EE2, 0x4701, {0xBD, 0x47, 0x8D, 0xDB, 0xF4, 0x25, 0xBB, 0xE5}}, 2};
    static const QRegularExpression address(QStringLiteral("[0-9A-F]{12}(?=(_C|\\\\|$))"));
    QHash<QString, int> result;
    for (const wchar_t* bus : {L"BTHENUM", L"BTHLE", L"BTHLEDEVICE"}) {
        ULONG size = 0;
        if (CM_Get_Device_ID_List_SizeW(&size, bus, CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT)) continue;
        std::vector<wchar_t> list(size + 1);
        if (CM_Get_Device_ID_ListW(bus, list.data(), size, CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT)) continue;
        for (const wchar_t* id = list.data(); *id; id += wcslen(id) + 1) {
            DEVINST device = 0;
            DEVPROPTYPE type = 0;
            BYTE value = 0;
            ULONG bytes = sizeof value;
            if (CM_Locate_DevNodeW(&device, const_cast<wchar_t*>(id), CM_LOCATE_DEVNODE_NORMAL) || CM_Get_DevNode_PropertyW(device, &level, &type, &value, &bytes, 0)) continue;
            if (const auto match = address.match(QString::fromWCharArray(id).toUpper()); match.hasMatch()) result.insert(match.captured(), value);
        }
    }
    return result;
}

void Bluetooth::publish() {
    background([this, found = m_found.values()]() mutable {
        const QHash<QString, int> levels = found.isEmpty() ? QHash<QString, int>() : batteries();
        for (auto& data : found) data.battery = levels.value(QString(data.address).remove(u':').toUpper(), -1);
        std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) {
            return std::tuple(!a.connected, !a.paired, a.name.toLower()) < std::tuple(!b.connected, !b.paired, b.name.toLower());
        });
        queue(this, [this, found] {
            const QList<QObject*> old = m_model.values();
            QList<QObject*> next;
            for (const auto& data : found) {
                if (data.name.isEmpty()) continue;
                BluetoothDevice* device = nullptr;
                for (QObject* o : old)
                    if (static_cast<BluetoothDevice*>(o)->id() == data.id) device = static_cast<BluetoothDevice*>(o);
                if (device) device->update(data);
                else device = new BluetoothDevice(data, this);
                next.append(device);
            }
            m_model.sync(next);
            for (QObject* o : old)
                if (!next.contains(o)) o->deleteLater();
        });
    });
}

// BluetoothDevice

void BluetoothDevice::update(const Data& data) {
    if (data == m_data) return;
    m_data = data;
    Q_EMIT changed();
}

void BluetoothDevice::pair() {
    background([id = m_data.id] {
        const auto pairing = DeviceInformation::CreateFromIdAsync(winrt::hstring(id.toStdWString())).get().Pairing().Custom();
        const auto token = pairing.PairingRequested([](auto&&, const DevicePairingRequestedEventArgs& args) { args.Accept(); });
        const auto status = pairing.PairAsync(DevicePairingKinds::ConfirmOnly).get().Status();
        pairing.PairingRequested(token);
        if (status != DevicePairingResultStatus::Paired && status != DevicePairingResultStatus::AlreadyPaired) qWarning() << "Bluetooth: could not pair, code" << int(status);
    });
}

void BluetoothDevice::forget() {
    background([id = m_data.id] { DeviceInformation::CreateFromIdAsync(winrt::hstring(id.toStdWString())).get().Pairing().UnpairAsync().get(); });
}

/// Through the driver of its speakers or microphone, the way the sound settings do it.
void BluetoothDevice::link(bool on) {
    background([address = QString(m_data.address).remove(u':'), name = m_data.name, on] {
        ComPtr<IMMDeviceEnumerator> all;
        ComPtr<IMMDeviceCollection> list;
        UINT count = 0;
        bool done = false;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all))) && SUCCEEDED(all->EnumAudioEndpoints(eAll, DEVICE_STATEMASK_ALL, &list))) list->GetCount(&count);
        for (UINT i = 0; i < count; i++) {
            ComPtr<IMMDevice> endpoint, driver;
            ComPtr<IDeviceTopology> topology, other;
            ComPtr<IConnector> connector, far_end;
            ComPtr<IPart> part;
            ComPtr<IKsControl> control;
            LPWSTR id = nullptr;
            if (FAILED(list->Item(i, &endpoint)) || FAILED(endpoint->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, nullptr, &topology)) || FAILED(topology->GetConnector(0, &connector)) || FAILED(connector->GetConnectedTo(&far_end)) || FAILED(far_end.As(&part)) || FAILED(part->GetTopologyObject(&other)) || FAILED(other->GetDeviceId(&id))) continue;
            const bool same = QString::fromWCharArray(id).contains(address, Qt::CaseInsensitive);
            if (same && SUCCEEDED(all->GetDevice(id, &driver)) && SUCCEEDED(driver->Activate(__uuidof(IKsControl), CLSCTX_ALL, nullptr, &control))) {
                KSPROPERTY property{};
                property.Set = KSPROPSETID_BtAudio;
                property.Id = on ? KSPROPERTY_ONESHOT_RECONNECT : KSPROPERTY_ONESHOT_DISCONNECT;
                property.Flags = KSPROPERTY_TYPE_GET;
                ULONG bytes = 0;
                done |= SUCCEEDED(control->KsProperty(&property, sizeof property, nullptr, 0, &bytes));
            }
            CoTaskMemFree(id);
        }
        if (!done) qWarning().noquote() << "Bluetooth: Windows does not let programs" << (on ? "connect" : "disconnect") << name;
    });
}
