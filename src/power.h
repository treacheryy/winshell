#pragma once
#include "model.h"
#include "native.h"

/// How Windows balances speed and power.
namespace PowerProfile {
Q_NAMESPACE
QML_ELEMENT
enum Enum { PowerSaver, Balanced, Performance };
Q_ENUM_NS(Enum)
}

/// Battery and power profile.
class Power : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Power)
    Q_PROPERTY(bool isPresent READ isPresent NOTIFY changed)
    Q_PROPERTY(bool isLaptopBattery READ isPresent NOTIFY changed)
    Q_PROPERTY(bool onBattery READ onBattery NOTIFY changed)
    /// 0 to 1.
    Q_PROPERTY(qreal percentage READ percentage NOTIFY changed)
    Q_PROPERTY(State state READ state NOTIFY changed)
    /// Seconds, 0 while it isn't known.
    Q_PROPERTY(qreal timeToEmpty READ timeToEmpty NOTIFY changed)
    Q_PROPERTY(qreal timeToFull READ timeToFull NOTIFY changed)
    /// Watts going in or out.
    Q_PROPERTY(qreal changeRate READ changeRate NOTIFY changed)
    Q_PROPERTY(PowerProfile::Enum profile READ profile WRITE setProfile NOTIFY profileChanged)
    /// For scripts written for Quickshell.
    Q_PROPERTY(Power* displayDevice READ self CONSTANT)
    Q_PROPERTY(ObjectModel* devices READ devices CONSTANT)
    Q_PROPERTY(bool hasPerformanceProfile READ isReady CONSTANT)
    /// What is left of the battery it was when new, 0 to 100.
    Q_PROPERTY(qreal healthPercentage MEMBER m_health NOTIFY changed)
    Q_PROPERTY(bool healthSupported READ healthSupported NOTIFY changed)
    Q_PROPERTY(bool ready READ isReady CONSTANT)

public:
    enum State { Unknown, Charging, Discharging, Empty, FullyCharged, PendingCharge, PendingDischarge };
    Q_ENUM(State)
    bool isPresent() const { return m_now.present; }
    bool onBattery() const { return m_now.onBattery; }
    qreal percentage() const { return m_now.percentage; }
    State state() const { return m_now.state; }
    qreal timeToEmpty() const { return m_now.toEmpty; }
    qreal timeToFull() const { return m_now.toFull; }
    qreal changeRate() const { return m_now.rate; }
    PowerProfile::Enum profile() const { return m_profile; }
    void setProfile(PowerProfile::Enum profile);
    Power* self() { return this; }
    ObjectModel* devices() { return &m_devices; }
    bool healthSupported() const { return m_health > 0; }
    bool isReady() const { return true; }

Q_SIGNALS:
    void changed();
    void profileChanged();

private:
    struct Now {
        bool present = false, onBattery = false;
        qreal percentage = 0, toEmpty = 0, toFull = 0, rate = 0;
        State state = Unknown;
        bool operator==(const Now&) const = default;
    };
    void read();
    Now m_now;
    qreal m_health = 0;
    ObjectModel m_devices;
    PowerProfile::Enum m_profile = PowerProfile::Balanced;
    QTimer m_timer;
};

/// Locks, signs out and turns the PC off.
class Session : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Session)
    Q_PROPERTY(bool locked READ locked NOTIFY lockedChanged)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    Q_PROPERTY(QString hostName READ hostName CONSTANT)
    /// File with the picture of the account.
    Q_PROPERTY(QString picture READ picture CONSTANT)

public:
    bool locked() const { return m_locked; }
    QString userName() const { return qEnvironmentVariable("USERNAME"); }
    QString hostName() const { return QSysInfo::machineHostName(); }
    QString picture() const;
    Q_INVOKABLE void lock();
    Q_INVOKABLE void logout();
    Q_INVOKABLE void suspend();
    Q_INVOKABLE void hibernate();
    Q_INVOKABLE void reboot();
    Q_INVOKABLE void shutdown();
    /// Until the next move of the mouse.
    Q_INVOKABLE void turnOffScreens();

Q_SIGNALS:
    void lockedChanged();

private:
    bool m_locked = false;
};

/// Says when nobody has touched mouse and keyboard for a while.
class IdleMonitor : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_PROPERTY(bool enabled MEMBER m_enabled NOTIFY settingsChanged)
    /// Seconds.
    Q_PROPERTY(qreal timeout MEMBER m_timeout NOTIFY settingsChanged)
    /// Not while a program keeps the screen on, such as a video.
    Q_PROPERTY(bool respectInhibitors MEMBER m_respect NOTIFY settingsChanged)
    Q_PROPERTY(bool isIdle READ isIdle NOTIFY isIdleChanged)

public:
    using QObject::QObject;
    bool isIdle() const { return m_idle; }
    void classBegin() override {}
    void componentComplete() override;

Q_SIGNALS:
    void settingsChanged();
    void isIdleChanged();

private:
    void check();
    QTimer m_timer;
    qreal m_timeout = 60;
    bool m_enabled = true, m_respect = true, m_idle = false;
};

/// Keeps the screen on.
class IdleInhibitor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    /// For scripts written for Quickshell.
    Q_PROPERTY(QObject* window MEMBER m_window NOTIFY windowChanged)

public:
    using QObject::QObject;
    ~IdleInhibitor() override { setEnabled(false); }
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);

Q_SIGNALS:
    void enabledChanged();
    void windowChanged();

private:
    QPointer<QObject> m_window;
    bool m_enabled = false;
};
