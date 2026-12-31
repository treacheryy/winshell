#include "panel.h"

#include <dwmapi.h>
#include <shellapi.h>

#include "shell.h"
#include "toplevels.h"

PanelWindow::PanelWindow() {
    setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    PanelLayout::instance()->add(this);
    // Only for its ticks. Its own time runs ahead while Windows doesn't hold back the pictures of a new window.
    m_run.setStartValue(0.0);
    m_run.setEndValue(1.0);
    m_run.setLoopCount(-1);
    connect(&m_run, &QVariantAnimation::valueChanged, this, &PanelWindow::step);
}

PanelWindow::~PanelWindow() {
    PanelLayout::instance()->remove(this);
}

void PanelWindow::update() {
    if (isComplete()) PanelLayout::instance()->schedule();
}

void PanelWindow::setAnchors(const Anchors& anchors) {
    if (anchors == m_anchors) return;
    m_anchors = anchors;
    Q_EMIT placementChanged();
    update();
}

void PanelWindow::setMargins(const Margins& margins) {
    if (margins == m_margins) return;
    m_margins = margins;
    Q_EMIT placementChanged();
    update();
}

void PanelWindow::setExclusiveZone(int zone) {
    if (zone == m_zone && m_mode == ExclusionMode::Normal) return;
    m_zone = zone;
    m_mode = ExclusionMode::Normal;
    Q_EMIT placementChanged();
    update();
}

void PanelWindow::setExclusionMode(ExclusionMode::Enum mode) {
    if (mode == m_mode) return;
    m_mode = mode;
    Q_EMIT placementChanged();
    update();
}

void PanelWindow::setLayer(Layer::Enum layer) {
    if (layer == m_layer) return;
    m_layer = layer;
    if (handle()) restack();
    Q_EMIT layerChanged();
}

void PanelWindow::setKeyboardFocus(KeyboardFocus::Enum focus) {
    if (focus == m_focus) return;
    m_focus = focus;
    setFlag(Qt::WindowDoesNotAcceptFocus, focus == KeyboardFocus::None);
    if (handle()) style();
    if (isVisible() && focus == KeyboardFocus::Exclusive) {
        m_before = GetForegroundWindow();
        activate();
    }
    Q_EMIT keyboardFocusChanged();
}

void PanelWindow::apply() {
    // Hiding can't wait, a screenshot tool or a game may come next.
    if (!wanted()) hideNow();
    PanelLayout::instance()->schedule();
}

void PanelWindow::style() {
    setExStyle(hwnd(), WS_EX_TOOLWINDOW | (takesFocus() ? 0 : WS_EX_NOACTIVATE), WS_EX_APPWINDOW | (takesFocus() ? WS_EX_NOACTIVATE : 0));
    const BOOL on = true;
    DwmSetWindowAttribute(hwnd(), DWMWA_TRANSITIONS_FORCEDISABLED, &on, sizeof on);
    const DWORD corner = corners() == Corners::Square ? DWMWCP_DONOTROUND : corners() == Corners::Round ? DWMWCP_ROUND : DWMWCP_ROUNDSMALL;
    DwmSetWindowAttribute(hwnd(), DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    const COLORREF line = DWMWA_COLOR_NONE;
    DwmSetWindowAttribute(hwnd(), DWMWA_BORDER_COLOR, &line, sizeof line);
    ShellWindow::style();
}

void PanelWindow::showAt(const QRect& rect) {
    create();
    place(rect);
    const bool back = std::exchange(m_leaving, false);
    if (isVisible() && !back) return restack();
    style();
    const bool exclusive = m_focus == KeyboardFocus::Exclusive;
    if (exclusive) m_before = GetForegroundWindow();
    // Not one that Qt activates by itself.
    setFlag(Qt::WindowDoesNotAcceptFocus, !takesFocus());
    if (!back) pose(m_motion == PanelMotion::None ? motion::Pose{1, 1} : motion::Pose{});
    QQuickWindow::setVisible(true);
    // Windows would have the topmost one drawn first. This keeps them in order, and the bars come before the rest.
    UpdateWindow(hwnd());
    style();
    restack();
    if (exclusive) activate();
    if (back) {
        // It never went away for Qt, so the shell wouldn't hear of it.
        Q_EMIT visibleChanged(true);
        move();
    } else if (m_motion != PanelMotion::None) {
        // The first picture can take long.
        connect(this, &QQuickWindow::frameSwapped, this, [this] {
            if (!m_leaving && isVisible()) move();
        }, Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));
    }
}

void PanelWindow::hideNow() {
    if (!isVisible() || m_leaving) return;
    const bool front = GetForegroundWindow() == hwnd();
    if (m_motion == PanelMotion::None) {
        QQuickWindow::setVisible(false);
    } else {
        m_leaving = true;
        Q_EMIT visibleChanged(false);
        move();
    }
    if (front && m_before && IsWindow(m_before)) takeForeground(m_before);
    m_before = nullptr;
}

void PanelWindow::move() {
    m_from = m_pose;
    m_since.start();
    m_run.start();
}

void PanelWindow::step() {
    // Setting it up counts as a tick
    if (!m_since.isValid()) return;
    const qint64 ms = m_since.elapsed();
    pose(motion::after(ms, m_from, !m_leaving));
    if (ms < motion::LENGTH) return;
    m_run.stop();
    m_since.invalidate();
    if (std::exchange(m_leaving, false)) QQuickWindow::setVisible(false);
}

void PanelWindow::pose(const motion::Pose& pose) {
    m_pose = pose;
    QQuickItem* item = contentItem();
    // With nothing at all to see, the first picture would leave out what takes long to prepare.
    item->setOpacity(qMax(0.004, pose.opacity));
    item->setScale(m_motion == PanelMotion::Pop ? 0.93 + 0.07 * pose.place : 1);
    const qreal away = m_motion == PanelMotion::Slide ? 1 - pose.place : 0;
    const int edge = layout::edgeOf(m_anchors);
    const bool across = edge == layout::Left || edge == layout::Right;
    item->setPosition({across ? (edge == layout::Left ? -away : away) * width() : 0, across ? 0 : (edge == layout::Top ? -away : away) * height()});
}

void PanelWindow::restack() {
    const ShellScreen* s = shellScreen();
    HWND after = HWND_TOPMOST;
    if (m_layer <= Layer::Bottom) after = HWND_BOTTOM;
    // Under a fullscreen window, which isn't topmost most of the time.
    else if (m_layer == Layer::Top && s && s->fullscreen()) after = HWND_NOTOPMOST;
    const bool topmost = GetWindowLongPtrW(hwnd(), GWL_EXSTYLE) & WS_EX_TOPMOST;
    if (after == HWND_TOPMOST && topmost) return;
    m_stacking = true;
    SetWindowPos(hwnd(), after, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (after == HWND_NOTOPMOST) SetWindowPos(hwnd(), GetForegroundWindow(), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    m_stacking = false;
}

bool PanelWindow::nativeEvent(const QByteArray& type, void* message, qintptr* result) {
    const auto* m = static_cast<MSG*>(message);
    if (m->message == WM_WINDOWPOSCHANGING && m_layer <= Layer::Bottom && !m_stacking) {
        auto* at = reinterpret_cast<WINDOWPOS*>(m->lParam);
        if (!(at->flags & SWP_NOZORDER)) at->hwndInsertAfter = HWND_BOTTOM;
    }
    return ShellWindow::nativeEvent(type, message, result);
}

// Motion

static QEasingCurve bezier(const QPointF& first, const QPointF& second) {
    QEasingCurve curve(QEasingCurve::BezierSpline);
    curve.addCubicBezierSegment(first, second, {1, 1});
    return curve;
}

motion::Pose motion::after(qreal ms, const Pose& from, bool arriving) {
    // Lengths and curves of the layers in end-4's Hyprland config.
    static const QEasingCurve arrive = bezier({0.05, 0.7}, {0.1, 1}), appear = bezier({0.1, 1}, {0, 1});
    static const QEasingCurve leave = bezier({0.52, 0.03}, {0.72, 0.08}), vanish = bezier({1, -0.1}, {0.7, 0.85});
    const auto mix = [&](qreal value, const QEasingCurve& curve, qreal length) {
        return ms >= length ? qreal(arriving) : value + (arriving - value) * curve.valueForProgress(ms / length);
    };
    return arriving ? Pose{mix(from.place, arrive, 270), mix(from.opacity, appear, 50)} : Pose{mix(from.place, leave, 240), mix(from.opacity, vanish, 270)};
}

// Placement

int layout::edgeOf(const Anchors& a) {
    // One edge, or three where the odd one counts.
    const bool across = a.left == a.right, down = a.top == a.bottom;
    if (across && !down) return a.top ? Top : Bottom;
    if (down && !across) return a.left ? Left : Right;
    return -1;
}

QRect layout::place(const Panel& p, const QRect& area) {
    const auto axis = [](bool first, bool last, int before, int after, int from, int length, int size, int& at, int& out) {
        out = first && last ? length - before - after : size;
        if (first) at = from + before;
        else if (last) at = from + length - out - after;
        else at = from + (length - out) / 2;
    };
    int x, y, width, height;
    axis(p.anchors.left, p.anchors.right, p.margins.left, p.margins.right, area.x(), area.width(), p.size.width(), x, width);
    axis(p.anchors.top, p.anchors.bottom, p.margins.top, p.margins.bottom, area.y(), area.height(), p.size.height(), y, height);
    return {x, y, qMax(1, width), qMax(1, height)};
}

PanelLayout* PanelLayout::instance() {
    static auto* one = new PanelLayout;
    return one;
}

PanelLayout::PanelLayout() {
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &PanelLayout::apply);
    WNDCLASSW type{};
    type.lpfnWndProc = proc;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"WinshellSpace";
    RegisterClassW(&type);
    connect(Native::instance(), &Native::workAreaChanged, this, &PanelLayout::schedule);
    connect(Native::instance(), &Native::taskbarCreated, this, [this] {
        // Explorer started again and knows nothing of the reserved space.
        for (const Strip& s : std::exchange(m_strips, {})) DestroyWindow(s.window);
        schedule();
    }, Qt::QueuedConnection); // reserve() can be waiting for Explorer when this comes in
    const auto watch = [this] {
        for (ShellScreen* s : Screens::instance()->all()) {
            connect(s, &ShellScreen::geometryChanged, this, &PanelLayout::schedule, Qt::UniqueConnection);
            connect(s, &ShellScreen::fullscreenChanged, this, &PanelLayout::schedule, Qt::UniqueConnection);
        }
        schedule();
    };
    connect(Screens::instance(), &Screens::changed, this, watch);
    watch();
    ToplevelManager::instance(); // knows what is fullscreen
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        for (const Strip& s : std::exchange(m_strips, {})) release(s.window);
    });
}

void PanelLayout::remove(PanelWindow* panel) {
    m_panels.removeOne(panel);
    schedule();
}

void PanelLayout::schedule() {
    if (!m_timer.isActive()) m_timer.start(0);
}

LRESULT CALLBACK PanelLayout::proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_APP && w == ABN_POSCHANGED) instance()->schedule();
    return DefWindowProcW(window, message, w, l);
}

static APPBARDATA barData(HWND window) {
    APPBARDATA data{.cbSize = sizeof data, .hWnd = window, .uCallbackMessage = WM_APP};
    return data;
}

static RECT strip(RECT area, layout::Edge edge, int length) {
    switch (edge) {
    case layout::Left: area.right = area.left + length; break;
    case layout::Top: area.bottom = area.top + length; break;
    case layout::Right: area.left = area.right - length; break;
    case layout::Bottom: area.top = area.bottom - length; break;
    }
    return area;
}

void PanelLayout::release(HWND bar) {
    APPBARDATA data = barData(bar);
    SHAppBarMessage(ABM_REMOVE, &data);
    DestroyWindow(bar);
}

/// How long Explorer gets to make room. Right after signing in it can be busy for a long time.
static int patience(int tries) {
    return 1000 << qMin(tries, 6);
}

int PanelLayout::reserve(ShellScreen* screen, layout::Edge edge, int length) {
    const HMONITOR monitor = screen->monitor();
    auto known = std::find_if(m_strips.begin(), m_strips.end(), [&](const Strip& s) { return s.monitor == monitor && s.edge == edge; });
    const MONITORINFO info = screen->info();
    const RECT full = info.rcMonitor, work = info.rcWork;
    const auto inset = [&](const RECT& inner) -> int {
        switch (edge) {
        case layout::Left: return inner.left - full.left;
        case layout::Top: return inner.top - full.top;
        case layout::Right: return full.right - inner.right;
        default: return full.bottom - inner.bottom;
        }
    };
    if (!length) {
        if (known == m_strips.end()) return inset(work);
        // The work area still has our own part in it for a moment. The change starts this over.
        const int own = known->length;
        release(known->window);
        m_strips.erase(known);
        return qMax(0, inset(work) - own);
    }
    // Explorer makes the room. Asked while it starts it would keep us waiting.
    if (!Native::instance()->hasTaskbar()) return 0;
    // A window of its own holds the space, so the panels can come and go in a reload without anything moving.
    if (known == m_strips.end()) {
        const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"WinshellSpace", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        APPBARDATA data = barData(window);
        SHAppBarMessage(ABM_NEW, &data);
        m_strips.append({monitor, edge, window, {}, 0});
        known = m_strips.end() - 1;
    }
    Strip& own = *known;
    APPBARDATA data = barData(own.window);
    // Explorer can lose what was set while it puts its taskbars away, on the second monitor above all.
    if (own.length == length && own.since.hasExpired(patience(own.tries))) {
        if (inset(work) >= inset(own.rect)) {
            own.tries = 0;
        } else {
            own.tries++;
            own.length = 0;
            SHAppBarMessage(ABM_REMOVE, &data);
            SHAppBarMessage(ABM_NEW, &data);
        }
    }
    data.uEdge = edge;
    data.rc = strip(full, edge, length);
    SHAppBarMessage(ABM_QUERYPOS, &data);
    // It only moves the outer side.
    data.rc = strip(data.rc, edge, length);
    // Setting the same again would tell the other bars, which would set theirs again.
    if (!EqualRect(&data.rc, &own.rect) || own.length != length) {
        SHAppBarMessage(ABM_SETPOS, &data);
        own.rect = data.rc;
        own.length = length;
        own.since.start();
        QTimer::singleShot(patience(own.tries) + 100, this, &PanelLayout::schedule);
    }
    return qMax(0, inset(own.rect) - length);
}

static_assert(int(layout::Left) == ABE_LEFT && int(layout::Top) == ABE_TOP && int(layout::Right) == ABE_RIGHT && int(layout::Bottom) == ABE_BOTTOM);

void PanelLayout::apply() {
    for (ShellScreen* screen : QList(Screens::instance()->all())) {
        QList<PanelWindow*> panels;
        for (PanelWindow* p : std::as_const(m_panels))
            if (p->isComplete() && p->wanted() && p->shellScreen() == screen && !Generation::isRetired(p)) panels.append(p);
        const qreal scale = screen->devicePixelRatio();

        const auto describe = [](const PanelWindow* p) {
            layout::Panel panel{p->m_anchors, p->m_margins, p->m_implicit, 0};
            const int edge = layout::edgeOf(p->m_anchors);
            if (p->m_mode == ExclusionMode::Ignore) panel.zone = -1;
            else if (p->m_mode == ExclusionMode::Normal) panel.zone = edge < 0 ? 0 : p->m_zone;
            else if (edge >= 0) panel.zone = edge == layout::Left || edge == layout::Right ? p->m_implicit.width() : p->m_implicit.height();
            return panel;
        };
        const auto margin = [](const layout::Panel& p, int edge) {
            return edge == layout::Left ? p.margins.left : edge == layout::Top ? p.margins.top : edge == layout::Right ? p.margins.right : p.margins.bottom;
        };

        int own[4] = {};
        for (const PanelWindow* p : std::as_const(panels))
            if (const layout::Panel d = describe(p); d.zone > 0) own[layout::edgeOf(d.anchors)] += d.zone + margin(d, layout::edgeOf(d.anchors));
        int others[4];
        for (int edge = 0; edge < 4; edge++) others[edge] = qRound(reserve(screen, layout::Edge(edge), qRound(own[edge] * scale)) / scale);

        const QRect full = screen->geometry();
        QRect area = full.adjusted(others[layout::Left], others[layout::Top], -others[layout::Right], -others[layout::Bottom]);
        QList<QPair<PanelWindow*, QRect>> places;
        for (PanelWindow* p : std::as_const(panels)) {
            const layout::Panel d = describe(p);
            if (d.zone <= 0) continue;
            places.append({p, layout::place(d, area)});
            const int edge = layout::edgeOf(d.anchors), length = d.zone + margin(d, edge);
            area.adjust(edge == layout::Left ? length : 0, edge == layout::Top ? length : 0, edge == layout::Right ? -length : 0, edge == layout::Bottom ? -length : 0);
        }
        for (PanelWindow* p : std::as_const(panels))
            if (const layout::Panel d = describe(p); d.zone <= 0) places.append({p, layout::place(d, d.zone < 0 ? full : area)});
        for (const auto& [panel, rect] : std::as_const(places)) panel->showAt(rect);
    }
    // Monitors that are gone.
    m_strips.removeIf([this](const Strip& s) {
        if (Screens::instance()->find(s.monitor)) return false;
        release(s.window);
        return true;
    });
}
