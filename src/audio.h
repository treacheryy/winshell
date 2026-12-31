#pragma once
#include <audioclient.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include "apps.h"
#include "model.h"
#include "native.h"

/// Speakers, a microphone, or the sound of one program.
class AudioNode : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("In Audio.nodes")
    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(QString name READ description NOTIFY nameChanged)
    Q_PROPERTY(QString description READ description NOTIFY nameChanged)
    Q_PROPERTY(QString nickname READ description NOTIFY nameChanged)
    Q_PROPERTY(bool isSink READ isSink CONSTANT)
    /// The sound of a program, not a device.
    Q_PROPERTY(bool isStream READ isStream CONSTANT)
    Q_PROPERTY(QString icon READ icon CONSTANT)
    Q_PROPERTY(int processId READ processId CONSTANT)
    /// 0 to 1.
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY volumeChanged)
    /// How loud it is right now, 0 to 1. Measured each time it's read.
    Q_PROPERTY(qreal peak READ peak NOTIFY neverChanged)
    // For scripts written for Quickshell.
    Q_PROPERTY(AudioNode* audio READ audio CONSTANT)
    Q_PROPERTY(bool ready READ isReady CONSTANT)
    Q_PROPERTY(QVariantMap properties READ properties CONSTANT)

public:
    enum Kind { Sink, Source, Stream };
    AudioNode(Kind kind, const QString& id, const QString& name, QObject* parent) : QObject(parent), m_kind(kind), m_id(id), m_name(name) {}
    ~AudioNode() override;
    QString id() const { return m_id; }
    QString description() const { return m_name; }
    bool isSink() const { return m_kind != Source; }
    bool isStream() const { return m_kind == Stream; }
    QString icon() const { return iconUrl(m_path); }
    int processId() const { return int(m_pid); }
    qreal volume() const { return m_volume; }
    void setVolume(qreal volume);
    bool muted() const { return m_muted; }
    void setMuted(bool muted);
    qreal peak() const;
    AudioNode* audio() { return this; }
    bool isReady() const { return true; }
    QVariantMap properties() const { return m_kind == Stream ? QVariantMap{{"application.name", m_name}, {"application.process.id", processId()}, {"application.icon-name", m_path}} : QVariantMap{}; }

Q_SIGNALS:
    void nameChanged();
    void volumeChanged();
    void neverChanged();

private:
    friend class Audio;
    void heard(qreal volume, bool muted);
    Kind m_kind;
    QString m_id, m_name, m_path;
    DWORD m_pid = 0;
    qreal m_volume = 0;
    bool m_muted = false;
    Microsoft::WRL::ComPtr<IAudioEndpointVolume> m_device;
    Microsoft::WRL::ComPtr<ISimpleAudioVolume> m_stream;
    Microsoft::WRL::ComPtr<IAudioMeterInformation> m_meter;
    /// Ends the callbacks from Windows.
    std::function<void()> m_forget;
};

/// Devices and programs that make sound.
class Audio : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Audio)
    /// Devices first, then programs.
    Q_PROPERTY(ObjectModel* nodes READ nodes CONSTANT)
    /// Null without speakers. Writing it picks others.
    Q_PROPERTY(AudioNode* defaultAudioSink READ sink WRITE setDefault NOTIFY defaultsChanged)
    Q_PROPERTY(AudioNode* defaultAudioSource READ source WRITE setDefault NOTIFY defaultsChanged)
    Q_PROPERTY(AudioNode* preferredDefaultAudioSink READ sink WRITE setDefault NOTIFY defaultsChanged)
    Q_PROPERTY(AudioNode* preferredDefaultAudioSource READ source WRITE setDefault NOTIFY defaultsChanged)
    Q_PROPERTY(bool ready READ isReady CONSTANT)
    /// A program listens to the microphone.
    Q_PROPERTY(bool microphoneInUse READ microphoneInUse NOTIFY microphoneInUseChanged)

public:
    ObjectModel* nodes() { return &m_model; }
    AudioNode* sink() const { return m_sink; }
    AudioNode* source() const { return m_source; }
    void setDefault(AudioNode* node);
    bool isReady() const { return true; }
    bool microphoneInUse() const { return m_listening; }

Q_SIGNALS:
    void defaultsChanged();
    void microphoneInUseChanged();

private:
    void devices();
    void streams();
    void publish();
    void heard(const QString& id, qreal volume, bool muted);
    AudioNode* addDevice(IMMDevice* device, AudioNode::Kind kind, const QString& id);
    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> m_all;
    ObjectModel m_model;
    QList<AudioNode*> m_devices, m_streams;
    QPointer<AudioNode> m_sink, m_source;
    QTimer m_later, m_laterStreams;
    std::function<void()> m_forgetSessions;
    void watchMicrophone();
    HKEY m_consent = nullptr;
    bool m_listening = false;
};
