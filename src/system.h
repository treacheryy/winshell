#pragma once
#include <array>

#include "native.h"
#include "screens.h"

/// How busy the PC is, measured every `interval` milliseconds.
class SystemStats : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int interval READ interval WRITE setInterval NOTIFY intervalChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    /// 0 to 1.
    Q_PROPERTY(qreal cpu MEMBER m_cpu NOTIFY updated)
    /// 0 to 1, of the busiest engine.
    Q_PROPERTY(qreal gpu MEMBER m_gpu NOTIFY updated)
    /// Bytes.
    Q_PROPERTY(qreal memoryUsed MEMBER m_memoryUsed NOTIFY updated)
    Q_PROPERTY(qreal memoryTotal MEMBER m_memoryTotal NOTIFY updated)
    Q_PROPERTY(qreal swapUsed MEMBER m_swapUsed NOTIFY updated)
    Q_PROPERTY(qreal swapTotal MEMBER m_swapTotal NOTIFY updated)
    /// Bytes per second.
    Q_PROPERTY(qreal networkDown MEMBER m_down NOTIFY updated)
    Q_PROPERTY(qreal networkUp MEMBER m_up NOTIFY updated)
    /// Seconds since Windows started.
    Q_PROPERTY(qreal uptime MEMBER m_uptime NOTIFY updated)

public:
    explicit SystemStats(QObject* parent = nullptr);
    ~SystemStats() override;
    int interval() const { return m_timer.interval(); }
    void setInterval(int interval);
    bool running() const { return m_timer.isActive(); }
    void setRunning(bool running);

Q_SIGNALS:
    void intervalChanged();
    void runningChanged();
    void updated();

private:
    void measure();
    QTimer m_timer;
    QElapsedTimer m_since;
    quint64 m_idle = 0, m_busy = 0, m_in = 0, m_out = 0;
    qreal m_cpu = 0, m_gpu = 0, m_memoryUsed = 0, m_memoryTotal = 0, m_swapUsed = 0, m_swapTotal = 0, m_down = 0, m_up = 0, m_uptime = 0;
    HANDLE m_query = nullptr, m_counter = nullptr;
};

/// Colours and wallpaper of Windows.
class WindowsTheme : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(WindowsTheme)
    /// Dark mode of Windows and of apps.
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY changed)
    Q_PROPERTY(QColor accentColor READ accentColor WRITE setAccentColor NOTIFY changed)
    /// Path of the picture on the first screen.
    Q_PROPERTY(QString wallpaper READ wallpaper WRITE setWallpaper NOTIFY changed)

public:
    bool dark() const { return m_dark; }
    void setDark(bool dark);
    QColor accentColor() const { return m_accent; }
    void setAccentColor(const QColor& color);
    QString wallpaper() const { return m_wallpaper; }
    /// Without a screen on all of them.
    Q_INVOKABLE void setWallpaper(const QString& path, ShellScreen* screen = nullptr);
    Q_INVOKABLE QString wallpaperOf(ShellScreen* screen) const;

Q_SIGNALS:
    void changed();

private:
    void read();
    bool m_dark = false;
    QColor m_accent;
    QString m_wallpaper;
};

/// The parts of the desktop that Explorer draws.
class Explorer : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Explorer)
    /// Hides the taskbar on all screens. It comes back when the shell ends, also when it crashes.
    Q_PROPERTY(bool taskbarVisible READ taskbarVisible WRITE setTaskbarVisible NOTIFY taskbarVisibleChanged)
    Q_PROPERTY(bool desktopIconsVisible READ desktopIconsVisible WRITE setDesktopIconsVisible NOTIFY desktopIconsVisibleChanged)

public:
    bool taskbarVisible() const { return m_taskbar; }
    void setTaskbarVisible(bool visible);
    bool desktopIconsVisible() const;
    void setDesktopIconsVisible(bool visible);
    /// The real one, not the one a tray host puts in front of it.
    static HWND taskbar();
    /// Run by a second process that waits for this one to end.
    static int guard(DWORD pid, int state);

Q_SIGNALS:
    void taskbarVisibleChanged();
    void desktopIconsVisibleChanged();

private:
    static void show(bool visible);
    bool m_taskbar = true;
    int m_state = 0;
    bool m_guarded = false;
    QTimer m_again;
};

/// Warmer or darker colours on all screens, such as a night light. Gone when the shell ends.
class ScreenFilter : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(ScreenFilter)
    /// Kelvin. 6500 leaves the colours alone, 3000 is a light bulb.
    Q_PROPERTY(int temperature READ temperature WRITE setTemperature NOTIFY changed)
    /// 0 to 1. Goes darker than the monitor can.
    Q_PROPERTY(qreal brightness READ brightness WRITE setBrightness NOTIFY changed)

public:
    int temperature() const { return m_temperature; }
    void setTemperature(int kelvin);
    qreal brightness() const { return m_brightness; }
    void setBrightness(qreal brightness);
    /// How much of red, green and blue is left.
    static std::array<float, 3> tint(int kelvin);

Q_SIGNALS:
    void changed();

private:
    void apply();
    int m_temperature = 6500;
    qreal m_brightness = 1;
    bool m_open = false;
};

/// Passwords and keys, in the Credential Manager of Windows. Only this user can read them.
class Secrets : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(Secrets)

public:
    /// Empty when there's none.
    Q_INVOKABLE QString get(const QString& name) const;
    /// Up to 2560 bytes. Empty text deletes it.
    Q_INVOKABLE bool set(const QString& name, const QString& text) const;
};
