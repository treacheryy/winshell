#include "screens.h"

#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#include <winioctl.h>
#include <ntddvdeo.h>

// Monitors take tens of milliseconds to answer, so they are asked from a thread.
class ShellScreen::Dimmer : public QObject {
public:
    Dimmer(ShellScreen* screen, HMONITOR monitor) : m_screen(screen), m_monitor(monitor) {
        moveToThread(&m_thread);
        m_thread.start();
        queue(this, [this] {
            open();
            const qreal now = read();
            queue(m_screen, [screen = m_screen, now] {
                screen->m_brightness = now;
                Q_EMIT screen->brightnessChanged();
            });
        });
    }
    ~Dimmer() override {
        m_thread.quit();
        m_thread.wait();
        if (m_physical.hPhysicalMonitor) DestroyPhysicalMonitor(m_physical.hPhysicalMonitor);
        if (m_panel != INVALID_HANDLE_VALUE) CloseHandle(m_panel);
    }
    void set(qreal value) {
        // While one is on its way only the last one counts.
        if (m_wanted.exchange(int(value * 100)) < 0) queue(this, [this] { write(m_wanted.exchange(-1) / 100.0); });
    }

private:
    void open() {
        DWORD now = 0, count = 0;
        if (GetNumberOfPhysicalMonitorsFromHMONITOR(m_monitor, &count) && count && GetPhysicalMonitorsFromHMONITOR(m_monitor, 1, &m_physical)) {
            if (GetMonitorBrightness(m_physical.hPhysicalMonitor, &m_min, &now, &m_max) && m_max > m_min) return;
            DestroyPhysicalMonitor(m_physical.hPhysicalMonitor);
            m_physical.hPhysicalMonitor = nullptr;
        }
        // The panel of a laptop doesn't speak DDC.
        // shortcut: every monitor without DDC is taken for that panel, tell them apart when that shows a slider too many.
        m_panel = CreateFileW(L"\\\\.\\LCD", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    }
    qreal read() {
        DWORD now = 0, size = 0;
        if (m_physical.hPhysicalMonitor && GetMonitorBrightness(m_physical.hPhysicalMonitor, &m_min, &now, &m_max)) return qreal(now - m_min) / (m_max - m_min);
        DISPLAY_BRIGHTNESS level{};
        if (m_panel != INVALID_HANDLE_VALUE && DeviceIoControl(m_panel, IOCTL_VIDEO_QUERY_DISPLAY_BRIGHTNESS, nullptr, 0, &level, sizeof level, &size, nullptr))
            return qMax(level.ucACBrightness, level.ucDCBrightness) / 100.0;
        return -1;
    }
    void write(qreal value) {
        DWORD size = 0;
        if (m_physical.hPhysicalMonitor) SetMonitorBrightness(m_physical.hPhysicalMonitor, DWORD(m_min + value * (m_max - m_min) + 0.5));
        const auto percent = UCHAR(value * 100 + 0.5);
        DISPLAY_BRIGHTNESS level{DISPLAYPOLICY_BOTH, percent, percent};
        if (m_panel != INVALID_HANDLE_VALUE) DeviceIoControl(m_panel, IOCTL_VIDEO_SET_DISPLAY_BRIGHTNESS, &level, sizeof level, nullptr, 0, &size, nullptr);
    }

    ShellScreen* m_screen;
    HMONITOR m_monitor;
    QThread m_thread;
    PHYSICAL_MONITOR m_physical{};
    HANDLE m_panel = INVALID_HANDLE_VALUE;
    DWORD m_min = 0, m_max = 100;
    std::atomic<int> m_wanted = -1;
};

ShellScreen::ShellScreen(QScreen* screen, QObject* parent)
    : QObject(parent), m_screen(screen), m_name(screen->name()), m_model(screen->model()), m_serial(screen->serialNumber()) {
    m_name.remove(QStringLiteral("\\\\.\\"));
    connect(screen, &QScreen::geometryChanged, this, &ShellScreen::geometryChanged);
    connect(screen, &QScreen::refreshRateChanged, this, &ShellScreen::geometryChanged);
    connect(screen, &QScreen::logicalDotsPerInchChanged, this, &ShellScreen::geometryChanged);
    connect(Native::instance(), &Native::workAreaChanged, this, &ShellScreen::workAreaChanged);
}

ShellScreen::~ShellScreen() = default;

HMONITOR ShellScreen::monitor() const {
    const auto* native = m_screen ? m_screen->nativeInterface<QNativeInterface::QWindowsScreen>() : nullptr;
    return native ? native->handle() : nullptr;
}

MONITORINFO ShellScreen::info() const {
    MONITORINFO info{.cbSize = sizeof info};
    GetMonitorInfoW(monitor(), &info);
    return info;
}

QRect ShellScreen::workArea() const {
    return Screens::instance()->toLogical(info().rcWork);
}

void ShellScreen::setFullscreen(bool fullscreen) {
    if (fullscreen == m_fullscreen) return;
    m_fullscreen = fullscreen;
    Q_EMIT fullscreenChanged();
}

qreal ShellScreen::brightness() {
    if (!m_dimmer && m_screen) m_dimmer = std::make_unique<Dimmer>(this, monitor());
    return m_brightness;
}

void ShellScreen::setBrightness(qreal brightness) {
    brightness = qBound(0.0, brightness, 1.0);
    if (this->brightness() < 0 || brightness == m_brightness) return;
    m_brightness = brightness;
    m_dimmer->set(brightness);
    Q_EMIT brightnessChanged();
}

Screens* Screens::instance() {
    static auto* one = new Screens;
    return one;
}

Screens::Screens() {
    connect(qApp, &QGuiApplication::screenAdded, this, &Screens::sync);
    connect(qApp, &QGuiApplication::screenRemoved, this, &Screens::sync, Qt::QueuedConnection);
    connect(qApp, &QGuiApplication::primaryScreenChanged, this, [this] {
        for (ShellScreen* s : std::as_const(m_all)) Q_EMIT s->geometryChanged();
    });
    sync();
}

void Screens::sync() {
    QList<ShellScreen*> next;
    for (QScreen* screen : QGuiApplication::screens()) {
        ShellScreen* known = find(screen);
        next.append(known ? known : new ShellScreen(screen, this));
    }
    const QList<ShellScreen*> old = std::exchange(m_all, next);
    if (old != next) Q_EMIT changed();
    for (ShellScreen* screen : old)
        if (!next.contains(screen)) screen->deleteLater();
}

ShellScreen* Screens::find(const QScreen* screen) const {
    for (ShellScreen* s : m_all)
        if (screen && s->handle() == screen) return s;
    return nullptr;
}

ShellScreen* Screens::find(HMONITOR monitor) const {
    for (ShellScreen* s : m_all)
        if (s->monitor() == monitor) return s;
    return nullptr;
}

ShellScreen* Screens::primary() const {
    ShellScreen* screen = find(QGuiApplication::primaryScreen());
    return screen ? screen : m_all.value(0);
}

QRect Screens::toLogical(const RECT& rect) const {
    const ShellScreen* screen = find(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST));
    if (!screen) return {rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top};
    const RECT origin = screen->info().rcMonitor;
    const qreal scale = screen->devicePixelRatio();
    return QRectF(screen->x() + (rect.left - origin.left) / scale, screen->y() + (rect.top - origin.top) / scale, (rect.right - rect.left) / scale, (rect.bottom - rect.top) / scale).toRect();
}

RECT Screens::toPhysical(const QRect& rect) const {
    const ShellScreen* screen = find(QGuiApplication::screenAt(rect.center()));
    if (!screen) screen = primary();
    if (!screen) return {rect.left(), rect.top(), rect.left() + rect.width(), rect.top() + rect.height()};
    const RECT origin = screen->info().rcMonitor;
    const qreal scale = screen->devicePixelRatio();
    const LONG left = origin.left + qRound((rect.x() - screen->x()) * scale), top = origin.top + qRound((rect.y() - screen->y()) * scale);
    return {left, top, left + qRound(rect.width() * scale), top + qRound(rect.height() * scale)};
}
