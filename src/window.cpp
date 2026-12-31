#include "window.h"

#include <dwmapi.h>

/// Windows can't let clicks through a part of a window, only through all of it. So this follows the cursor
/// while it's over a part that is masked out, and takes the clicks back when it leaves.
class PassThrough : public QObject {
public:
    static PassThrough* instance() {
        static auto* one = new PassThrough;
        return one;
    }
    void start(ShellWindow* window) {
        setExStyle(window->hwnd(), WS_EX_TRANSPARENT | WS_EX_LAYERED, 0);
        SetLayeredWindowAttributes(window->hwnd(), 0, 255, LWA_ALPHA);
        m_windows.insert(window);
        if (!m_timer.isActive()) m_timer.start(15, Qt::PreciseTimer, this);
    }
    void stop(ShellWindow* window, bool alive = true) {
        if (m_windows.remove(window) && alive) setExStyle(window->hwnd(), 0, WS_EX_TRANSPARENT);
        if (m_windows.isEmpty()) m_timer.stop();
    }

protected:
    void timerEvent(QTimerEvent*) override {
        POINT at;
        GetCursorPos(&at);
        if (at.x == m_last.x && at.y == m_last.y && ++m_still % 8) return;
        m_last = at;
        for (ShellWindow* window : QSet(m_windows)) {
            RECT rect;
            GetWindowRect(window->hwnd(), &rect);
            if (!PtInRect(&rect, at) || window->takes(at)) stop(window);
        }
    }

private:
    QSet<ShellWindow*> m_windows;
    QBasicTimer m_timer;
    POINT m_last{};
    int m_still = 0;
};

ShellWindow::ShellWindow() {
    setColor(Qt::white);
    connect(this, &QWindow::visibleChanged, this, &ShellWindow::backingWindowVisibleChanged);
}

ShellWindow::~ShellWindow() {
    PassThrough::instance()->stop(this, false);
}

ShellWindowAttached* ShellWindow::qmlAttachedProperties(QObject* object) {
    return new ShellWindowAttached(object);
}

void ShellWindow::componentComplete() {
    m_complete = true;
    apply();
}

void ShellWindow::setWanted(bool wanted) {
    if (wanted == m_wanted) return;
    m_wanted = wanted;
    Q_EMIT wantedChanged();
    if (m_complete) apply();
}

void ShellWindow::setImplicitWidth(int width) {
    if (width == m_implicit.width()) return;
    m_implicit.setWidth(width);
    Q_EMIT implicitSizeChanged();
    if (m_complete) apply();
}

void ShellWindow::setImplicitHeight(int height) {
    if (height == m_implicit.height()) return;
    m_implicit.setHeight(height);
    Q_EMIT implicitSizeChanged();
    if (m_complete) apply();
}

ShellScreen* ShellWindow::shellScreen() const {
    return m_screen ? m_screen.data() : Screens::instance()->primary();
}

void ShellWindow::setShellScreen(ShellScreen* screen) {
    if (screen == m_screen) return;
    m_screen = screen;
    Q_EMIT shellScreenChanged();
    if (m_complete) apply();
}

void ShellWindow::setMask(Region* mask) {
    if (mask == m_mask) return;
    m_mask = mask;
    if (!mask && handle()) PassThrough::instance()->stop(this);
    Q_EMIT maskChanged();
}

void ShellWindow::setBackdrop(Backdrop::Enum backdrop) {
    if (backdrop == m_backdrop) return;
    m_backdrop = backdrop;
    if (handle()) style();
    Q_EMIT backdropChanged();
}

void ShellWindow::setBackdropColor(const QColor& color) {
    if (color == m_backdropColor) return;
    m_backdropColor = color;
    if (handle()) style();
    Q_EMIT backdropChanged();
}

void ShellWindow::setCorners(Corners::Enum corners) {
    if (corners == m_corners) return;
    m_corners = corners;
    if (handle()) style();
    Q_EMIT cornersChanged();
}

bool ShellWindow::takes(POINT at) {
    if (!m_mask) return true;
    ScreenToClient(hwnd(), &at);
    return m_mask->contains(QPointF(at.x, at.y) / devicePixelRatio());
}

/// user32 has this without a header.
static void setAccent(HWND window, Backdrop::Enum backdrop, const QColor& color) {
    struct Accent {
        int state, flags;
        DWORD color;
        int animation;
    };
    struct Data {
        int attribute;
        void* data;
        SIZE_T size;
    };
    static const auto set = reinterpret_cast<BOOL(WINAPI*)(HWND, Data*)>(GetProcAddress(GetModuleHandleW(L"user32"), "SetWindowCompositionAttribute"));
    if (!set) return;
    // Acrylic with no alpha at all is drawn solid.
    const int alpha = backdrop == Backdrop::Acrylic ? qMax(1, color.alpha()) : color.alpha();
    Accent accent{backdrop == Backdrop::Blur ? 3 : backdrop == Backdrop::Acrylic ? 4 : 0, 0, DWORD(alpha << 24 | color.blue() << 16 | color.green() << 8 | color.red()), 0};
    Data data{19, &accent, sizeof accent};
    set(window, &data);
}

void ShellWindow::style() {
    const HWND window = hwnd();
    const bool behind = m_backdrop == Backdrop::Mica || m_backdrop == Backdrop::MicaAlt;
    setAccent(window, m_backdrop, m_backdropColor);
    const DWORD type = m_backdrop == Backdrop::Mica ? DWMSBT_MAINWINDOW : m_backdrop == Backdrop::MicaAlt ? DWMSBT_TABBEDWINDOW : DWMSBT_NONE;
    DwmSetWindowAttribute(window, DWMWA_SYSTEMBACKDROP_TYPE, &type, sizeof type);
    if (behind) {
        const MARGINS all{-1, -1, -1, -1};
        DwmExtendFrameIntoClientArea(window, &all);
    }
}

void ShellWindow::place(const QRect& rect) {
    if (ShellScreen* s = shellScreen(); s && s->handle() && screen() != s->handle()) setScreen(s->handle());
    if (rect != geometry()) setGeometry(rect);
}

bool ShellWindow::nativeEvent(const QByteArray&, void* message, qintptr* result) {
    const auto* m = static_cast<MSG*>(message);
    if (m->message == WM_NCHITTEST && m_mask && !takes({GET_X_LPARAM(m->lParam), GET_Y_LPARAM(m->lParam)})) {
        PassThrough::instance()->start(this);
        *result = HTTRANSPARENT;
        return true;
    }
    if (m->message == WM_MOUSEACTIVATE && !takesFocus()) {
        *result = MA_NOACTIVATE;
        return true;
    }
    return false;
}

bool ShellWindow::event(QEvent* event) {
    if (event->type() == QEvent::PlatformSurface && static_cast<QPlatformSurfaceEvent*>(event)->surfaceEventType() == QPlatformSurfaceEvent::SurfaceCreated) {
        // The handle isn't there yet inside of the event.
        queue(this, [this] {
            if (handle()) style();
        });
    }
    if (event->type() == QEvent::Close) {
        const bool done = QQuickWindow::event(event);
        if (event->isAccepted() && m_wanted) {
            m_wanted = false;
            Q_EMIT wantedChanged();
            Q_EMIT closed();
        }
        return done;
    }
    return QQuickWindow::event(event);
}

// Attached

ShellWindowAttached::ShellWindowAttached(QObject* object) : QObject(object) {
    if (auto* item = qobject_cast<QQuickItem*>(object)) connect(item, &QQuickItem::windowChanged, this, &ShellWindowAttached::windowChanged);
}

QObject* ShellWindowAttached::window() const {
    for (QObject* at = parent(); at; at = at->parent()) {
        if (auto* item = qobject_cast<QQuickItem*>(at)) return item->window();
        if (qobject_cast<ShellWindow*>(at)) return at;
    }
    return nullptr;
}

QQuickItem* ShellWindowAttached::contentItem() const {
    auto* window = qobject_cast<QQuickWindow*>(this->window());
    return window ? window->contentItem() : nullptr;
}

// FloatingWindow

FloatingWindow::FloatingWindow() {
    m_implicit = {800, 600};
    connect(this, &QWindow::windowStateChanged, this, &FloatingWindow::stateChanged);
    const auto smaller = [this] { Q_EMIT minimumSizeChanged(); };
    const auto larger = [this] { Q_EMIT maximumSizeChanged(); };
    connect(this, &QWindow::minimumWidthChanged, this, smaller);
    connect(this, &QWindow::minimumHeightChanged, this, smaller);
    connect(this, &QWindow::maximumWidthChanged, this, larger);
    connect(this, &QWindow::maximumHeightChanged, this, larger);
}

void FloatingWindow::setTitleBar(bool on) {
    if (on == titleBar()) return;
    setFlag(Qt::ExpandedClientAreaHint, !on);
    setFlag(Qt::NoTitleBarBackgroundHint, !on);
    if (handle()) style();
    Q_EMIT titleBarChanged();
}

void FloatingWindow::setButtons(bool on) {
    if (on == buttons()) return;
    setFlag(Qt::CustomizeWindowHint, !on);
    if (handle()) style();
    Q_EMIT buttonsChanged();
}

void FloatingWindow::apply() {
    if (!wanted()) return hide();
    if (!m_placed) {
        m_placed = true;
        QRect rect({}, m_implicit);
        if (const ShellScreen* s = shellScreen()) rect.moveCenter(s->workArea().center());
        place(rect);
    }
    if (isVisible()) return;
    create();
    style();
    QQuickWindow::setVisible(true);
    takeForeground(hwnd());
}

void FloatingWindow::style() {
    // 0 is whatever Windows does with ordinary windows.
    const DWORD corner = corners() == Corners::Square ? DWMWCP_DEFAULT : corners() == Corners::Round ? DWMWCP_ROUND : DWMWCP_ROUNDSMALL;
    DwmSetWindowAttribute(hwnd(), DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    if (!buttons()) {
        // Qt leaves these out with the buttons. Without them the frame is white and the window can't snap or minimize.
        SetWindowLongPtrW(hwnd(), GWL_STYLE, GetWindowLongPtrW(hwnd(), GWL_STYLE) | WS_CAPTION | WS_MAXIMIZEBOX | WS_MINIMIZEBOX);
        SetWindowPos(hwnd(), nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    ShellWindow::style();
}
