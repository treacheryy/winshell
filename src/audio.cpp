#include "audio.h"

#include <audiopolicy.h>
#include <endpointvolume.h>
#include <initguid.h>
#include <propkeydef.h>
#include <functiondiscoverykeys_devpkey.h>
#include <mmdeviceapi.h>
#include <propvarutil.h>
#include <wrl/implements.h>

#include "apps.h"

using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

/// Behind the default device in the settings of Windows. Without a header, and the same since Windows 7.
struct __declspec(uuid("F8679F50-850A-41CF-9C72-430F290290C8")) IPolicyConfig : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Unused1() = 0;
    virtual HRESULT STDMETHODCALLTYPE Unused2() = 0;
    virtual HRESULT STDMETHODCALLTYPE Unused3() = 0;
    virtual HRESULT STDMETHODCALLTYPE Unused4() = 0;
    virtual HRESULT STDMETHODCALLTYPE Unused5() = 0;
    virtual HRESULT STDMETHODCALLTYPE Unused6() = 0;
    virtual HRESULT STDMETHODCALLTYPE Unused7() = 0;
    virtual HRESULT STDMETHODCALLTYPE Unused8() = 0;
    virtual HRESULT STDMETHODCALLTYPE Unused9() = 0;
    virtual HRESULT STDMETHODCALLTYPE Unused10() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR id, ERole role) = 0;
};
static constexpr CLSID PolicyConfigClient{0x870AF99C, 0x171D, 0x4F9E, {0xAF, 0x0D, 0xE6, 0x3D, 0xF4, 0x0C, 0x2B, 0xC9}};

// Windows calls all of these on threads of its own.
namespace {

struct DeviceVolume : RuntimeClass<RuntimeClassFlags<ClassicCom>, IAudioEndpointVolumeCallback> {
    std::function<void(qreal, bool)> heard;
    HRESULT STDMETHODCALLTYPE OnNotify(AUDIO_VOLUME_NOTIFICATION_DATA* data) override {
        heard(data->fMasterVolume, data->bMuted);
        return S_OK;
    }
};

struct DeviceList : RuntimeClass<RuntimeClassFlags<ClassicCom>, IMMNotificationClient> {
    std::function<void()> changed;
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return changed(), S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return changed(), S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return changed(), S_OK; }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override { return changed(), S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};

struct SessionList : RuntimeClass<RuntimeClassFlags<ClassicCom>, IAudioSessionNotification> {
    std::function<void()> changed;
    HRESULT STDMETHODCALLTYPE OnSessionCreated(IAudioSessionControl*) override { return changed(), S_OK; }
};

struct SessionEvents : RuntimeClass<RuntimeClassFlags<ClassicCom>, IAudioSessionEvents> {
    std::function<void(qreal, bool)> heard;
    std::function<void()> changed;
    HRESULT STDMETHODCALLTYPE OnDisplayNameChanged(LPCWSTR, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnIconPathChanged(LPCWSTR, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnSimpleVolumeChanged(float volume, BOOL muted, LPCGUID) override { return heard(volume, muted), S_OK; }
    HRESULT STDMETHODCALLTYPE OnChannelVolumeChanged(DWORD, float*, DWORD, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnGroupingParamChanged(LPCGUID, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnStateChanged(AudioSessionState) override { return changed(), S_OK; }
    HRESULT STDMETHODCALLTYPE OnSessionDisconnected(AudioSessionDisconnectReason) override { return changed(), S_OK; }
};

}

// AudioNode

AudioNode::~AudioNode() {
    if (m_forget) m_forget();
}

void AudioNode::heard(qreal volume, bool muted) {
    if (qFuzzyCompare(volume + 1, m_volume + 1) && muted == m_muted) return;
    m_volume = volume;
    m_muted = muted;
    Q_EMIT volumeChanged();
}

void AudioNode::setVolume(qreal volume) {
    volume = qBound(0.0, volume, 1.0);
    if (m_device) m_device->SetMasterVolumeLevelScalar(float(volume), nullptr);
    if (m_stream) m_stream->SetMasterVolume(float(volume), nullptr);
    heard(volume, m_muted);
}

void AudioNode::setMuted(bool muted) {
    if (m_device) m_device->SetMute(muted, nullptr);
    if (m_stream) m_stream->SetMute(muted, nullptr);
    heard(m_volume, muted);
}

qreal AudioNode::peak() const {
    float value = 0;
    if (m_meter) m_meter->GetPeakValue(&value);
    return value;
}

// Audio

Audio::Audio() {
    for (QTimer* timer : {&m_later, &m_laterStreams}) {
        timer->setSingleShot(true);
        timer->setInterval(50);
    }
    connect(&m_later, &QTimer::timeout, this, &Audio::devices);
    connect(&m_laterStreams, &QTimer::timeout, this, &Audio::streams);
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&m_all)))) return;
    const auto list = Make<DeviceList>();
    list->changed = [this] { queue(this, [this] { m_later.start(); }); };
    m_all->RegisterEndpointNotificationCallback(list.Get());
    // Windows may still call after the program has begun to end.
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this, list] {
        m_all->UnregisterEndpointNotificationCallback(list.Get());
        if (m_forgetSessions) std::exchange(m_forgetSessions, {})();
        for (AudioNode* node : m_devices + m_streams)
            if (node->m_forget) std::exchange(node->m_forget, {})();
    });
    devices();
    watchMicrophone();
}

/// Windows writes down when each program began to listen and when it stopped, 0 for not yet.
static bool microphoneUsed(QSettings& settings) {
    for (const QString& program : settings.childGroups()) {
        settings.beginGroup(program);
        const QVariant stopped = settings.value("LastUsedTimeStop");
        const bool used = (stopped.isValid() && !stopped.toULongLong()) || (program == u"NonPackaged" && microphoneUsed(settings));
        settings.endGroup();
        if (used) return true;
    }
    return false;
}

void Audio::watchMicrophone() {
    static const QString key = QStringLiteral("Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone");
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key.toStdWString().c_str(), 0, KEY_NOTIFY, &m_consent)) return;
    const HANDLE event = CreateEventW(nullptr, false, false, nullptr);
    const auto look = [this, event] {
        RegNotifyChangeKeyValue(m_consent, true, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET, event, true);
        QSettings settings(QStringLiteral("HKEY_CURRENT_USER\\") + key, QSettings::NativeFormat);
        if (const bool used = microphoneUsed(settings); used != std::exchange(m_listening, used)) Q_EMIT microphoneInUseChanged();
    };
    connect(new QWinEventNotifier(event, this), &QWinEventNotifier::activated, this, look);
    look();
}

static QString idOf(IMMDevice* device) {
    LPWSTR id = nullptr;
    if (!device || FAILED(device->GetId(&id))) return {};
    const QString text = QString::fromWCharArray(id);
    CoTaskMemFree(id);
    return text;
}

AudioNode* Audio::addDevice(IMMDevice* device, AudioNode::Kind kind, const QString& id) {
    ComPtr<IPropertyStore> store;
    PROPVARIANT value;
    PropVariantInit(&value);
    QString name;
    if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) && SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &value)) && value.vt == VT_LPWSTR) name = QString::fromWCharArray(value.pwszVal);
    PropVariantClear(&value);
    auto* node = new AudioNode(kind, id, name, this);
    device->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr, &node->m_meter);
    if (SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &node->m_device))) {
        float volume = 0;
        BOOL muted = false;
        node->m_device->GetMasterVolumeLevelScalar(&volume);
        node->m_device->GetMute(&muted);
        node->heard(volume, muted);
        const auto callback = Make<DeviceVolume>();
        callback->heard = [this, id](qreal v, bool m) { queue(this, [this, id, v, m] { heard(id, v, m); }); };
        node->m_device->RegisterControlChangeNotify(callback.Get());
        node->m_forget = [volume = node->m_device, callback] { volume->UnregisterControlChangeNotify(callback.Get()); };
    }
    return node;
}

void Audio::devices() {
    QList<AudioNode*> next;
    for (const auto [flow, kind] : {std::pair{eRender, AudioNode::Sink}, std::pair{eCapture, AudioNode::Source}}) {
        ComPtr<IMMDeviceCollection> list;
        UINT count = 0;
        if (FAILED(m_all->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &list))) continue;
        list->GetCount(&count);
        for (UINT i = 0; i < count; i++) {
            ComPtr<IMMDevice> device;
            if (FAILED(list->Item(i, &device))) continue;
            const QString id = idOf(device.Get());
            const auto known = std::find_if(m_devices.begin(), m_devices.end(), [&](const AudioNode* n) { return n->m_id == id; });
            next.append(known != m_devices.end() ? *known : addDevice(device.Get(), AudioNode::Kind(kind), id));
        }
    }
    const QList<AudioNode*> old = std::exchange(m_devices, next);
    const auto pick = [&](EDataFlow flow) -> AudioNode* {
        ComPtr<IMMDevice> device;
        m_all->GetDefaultAudioEndpoint(flow, eMultimedia, &device);
        const QString id = idOf(device.Get());
        for (AudioNode* node : next)
            if (node->m_id == id) return node;
        return nullptr;
    };
    AudioNode *sink = pick(eRender), *source = pick(eCapture);
    const bool other = sink != m_sink, changed = other || source != m_source;
    m_sink = sink;
    m_source = source;
    publish();
    for (AudioNode* node : old)
        if (!next.contains(node)) node->deleteLater();
    if (changed) Q_EMIT defaultsChanged();
    if (other || !m_forgetSessions) streams();
}

/// Of the default speakers, like the volume mixer.
void Audio::streams() {
    if (m_forgetSessions) std::exchange(m_forgetSessions, {})();
    QList<AudioNode*> next;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioSessionManager2> manager;
    if (SUCCEEDED(m_all->GetDefaultAudioEndpoint(eRender, eMultimedia, &device)) && SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &manager))) {
        const auto made = Make<SessionList>();
        const auto later = [this] { queue(this, [this] { m_laterStreams.start(); }); };
        made->changed = later;
        ComPtr<IAudioSessionEnumerator> list;
        int count = 0;
        // Windows only reports new ones once the list has been read.
        manager->RegisterSessionNotification(made.Get());
        m_forgetSessions = [manager, made] { manager->UnregisterSessionNotification(made.Get()); };
        if (SUCCEEDED(manager->GetSessionEnumerator(&list))) list->GetCount(&count);
        for (int i = 0; i < count; i++) {
            ComPtr<IAudioSessionControl> control;
            ComPtr<IAudioSessionControl2> about;
            AudioSessionState state;
            if (FAILED(list->GetSession(i, &control)) || FAILED(control.As(&about)) || FAILED(control->GetState(&state)) || state == AudioSessionStateExpired) continue;
            DWORD pid = 0;
            LPWSTR text = nullptr;
            about->GetProcessId(&pid);
            if (!pid || about->IsSystemSoundsSession() == S_OK || FAILED(about->GetSessionInstanceIdentifier(&text))) continue;
            const QString id = QString::fromWCharArray(text);
            CoTaskMemFree(text);
            const auto known = std::find_if(m_streams.begin(), m_streams.end(), [&](const AudioNode* n) { return n->m_id == id; });
            if (known != m_streams.end()) {
                next.append(*known);
                continue;
            }
            const QString path = processPath(pid);
            QString name;
            if (SUCCEEDED(control->GetDisplayName(&text))) {
                name = QString::fromWCharArray(text);
                CoTaskMemFree(text);
            }
            const DesktopEntry* entry = DesktopEntries::instance()->heuristicLookup(path);
            if (name.isEmpty() || name.startsWith(u'@')) name = entry ? entry->name : QFileInfo(path).completeBaseName();
            auto* node = new AudioNode(AudioNode::Stream, id, name, this);
            node->m_pid = pid;
            node->m_path = path;
            control.As(&node->m_meter);
            if (SUCCEEDED(control.As(&node->m_stream))) {
                float volume = 0;
                BOOL muted = false;
                node->m_stream->GetMasterVolume(&volume);
                node->m_stream->GetMute(&muted);
                node->heard(volume, muted);
            }
            const auto events = Make<SessionEvents>();
            events->heard = [this, id](qreal v, bool m) { queue(this, [this, id, v, m] { heard(id, v, m); }); };
            events->changed = later;
            control->RegisterAudioSessionNotification(events.Get());
            node->m_forget = [control, events] { control->UnregisterAudioSessionNotification(events.Get()); };
            next.append(node);
        }
    }
    const QList<AudioNode*> old = std::exchange(m_streams, next);
    publish();
    for (AudioNode* node : old)
        if (!next.contains(node)) node->deleteLater();
}

/// The node may be gone by the time a callback arrives.
void Audio::heard(const QString& id, qreal volume, bool muted) {
    for (AudioNode* node : m_devices + m_streams)
        if (node->m_id == id) node->heard(volume, muted);
}

void Audio::publish() {
    QList<QObject*> all;
    for (AudioNode* node : m_devices + m_streams) all.append(node);
    m_model.sync(all);
}

void Audio::setDefault(AudioNode* node) {
    if (!node || node->isStream()) return;
    ComPtr<IPolicyConfig> policy;
    if (FAILED(CoCreateInstance(PolicyConfigClient, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&policy)))) return void(qWarning() << "Windows does not let programs pick the speakers");
    for (const ERole role : {eConsole, eMultimedia, eCommunications}) policy->SetDefaultEndpoint(node->m_id.toStdWString().c_str(), role);
}
