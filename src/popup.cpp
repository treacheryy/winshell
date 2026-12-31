#include "popup.h"

#include <dwmapi.h>

#include "keys.h"

QObject* PopupAnchor::window() const {
    return m_item ? m_item->window() : m_window.data();
}

void PopupAnchor::setWindow(QObject* window) {
    if (window == m_window) return;
    m_window = qobject_cast<QQuickWindow*>(window);
    follow();
}

void PopupAnchor::follow() {
    if (m_followed) disconnect(m_followed, nullptr, this, nullptr);
    m_followed = qobject_cast<QQuickWindow*>(window());
    if (m_followed) {
        connect(m_followed, &QWindow::xChanged, this, &PopupAnchor::changed);
        connect(m_followed, &QWindow::yChanged, this, &PopupAnchor::changed);
    }
    Q_EMIT changed();
}

void PopupAnchor::setItem(QQuickItem* item) {
    if (item == m_item) return;
    if (m_item) disconnect(m_item, nullptr, this, nullptr);
    m_item = item;
    if (item) {
        connect(item, &QQuickItem::windowChanged, this, &PopupAnchor::follow);
        connect(item, &QQuickItem::xChanged, this, &PopupAnchor::changed);
        connect(item, &QQuickItem::yChanged, this, &PopupAnchor::changed);
        connect(item, &QQuickItem::widthChanged, this, &PopupAnchor::changed);
        connect(item, &QQuickItem::heightChanged, this, &PopupAnchor::changed);
    }
    follow();
}

QRect PopupAnchor::placed(const QRectF& a, const QSize& size, edges::Flags edges, edges::Flags gravity, int adjustment, const QRect& bounds) {
    // One axis at a time, near is left or top.
    const auto axis = [](qreal from, qreal length, qreal size, bool edgeNear, bool edgeFar, bool gravityNear, bool gravityFar, bool flip, bool slide, qreal least, qreal most) {
        const auto at = [&](bool en, bool ef, bool gn, bool gf) {
            const qreal point = en == ef ? from + length / 2 : en ? from : from + length;
            return gn == gf ? point - size / 2 : gn ? point - size : point;
        };
        qreal x = at(edgeNear, edgeFar, gravityNear, gravityFar);
        if (flip && (x < least || x + size > most)) {
            const qreal other = at(edgeFar, edgeNear, gravityFar, gravityNear);
            if (other >= least && other + size <= most) x = other;
        }
        return slide ? qMax(least, qMin(x, most - size)) : x;
    };
    const qreal x = axis(a.x(), a.width(), size.width(), edges & edges::Left, edges & edges::Right, gravity & edges::Left, gravity & edges::Right,
                         adjustment & PopupAdjustment::FlipX, adjustment & PopupAdjustment::SlideX, bounds.x(), bounds.x() + bounds.width());
    const qreal y = axis(a.y(), a.height(), size.height(), edges & edges::Top, edges & edges::Bottom, gravity & edges::Top, gravity & edges::Bottom,
                         adjustment & PopupAdjustment::FlipY, adjustment & PopupAdjustment::SlideY, bounds.y(), bounds.y() + bounds.height());
    return QRect(QPointF(x, y).toPoint(), size);
}

QRect PopupAnchor::placed(const QSize& size) const {
    const auto* window = qobject_cast<QQuickWindow*>(this->window());
    if (!window) return QRect(QCursor::pos(), size);
    QRectF rect = m_item ? m_item->mapRectToScene({0, 0, m_item->width(), m_item->height()}) : m_rect;
    rect = rect.marginsAdded(QMarginsF(-m_margins.left, -m_margins.top, -m_margins.right, -m_margins.bottom)).translated(window->position());
    QRect bounds = window->screen()->geometry();
    QSize fits = size;
    if (m_adjustment & PopupAdjustment::ResizeX) fits.setWidth(qMin(fits.width(), bounds.width()));
    if (m_adjustment & PopupAdjustment::ResizeY) fits.setHeight(qMin(fits.height(), bounds.height()));
    return placed(rect, fits, m_edges, m_gravity, m_adjustment, bounds);
}

PopupWindow::PopupWindow() {
    setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    setWanted(false);
    connect(&m_anchor, &PopupAnchor::changed, this, [this] {
        if (isComplete() && isVisible()) apply();
    });
}

void PopupWindow::setGrabFocus(bool grab) {
    if (grab == m_grab) return;
    m_grab = grab;
    setFlag(Qt::WindowDoesNotAcceptFocus, !grab);
    if (handle()) style();
    Q_EMIT grabFocusChanged();
}

void PopupWindow::style() {
    setExStyle(hwnd(), WS_EX_TOOLWINDOW | (m_grab ? 0 : WS_EX_NOACTIVATE), WS_EX_APPWINDOW | (m_grab ? WS_EX_NOACTIVATE : 0));
    const BOOL on = true;
    DwmSetWindowAttribute(hwnd(), DWMWA_TRANSITIONS_FORCEDISABLED, &on, sizeof on);
    const DWORD corner = corners() == Corners::Square ? DWMWCP_DONOTROUND : corners() == Corners::Round ? DWMWCP_ROUND : DWMWCP_ROUNDSMALL;
    DwmSetWindowAttribute(hwnd(), DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    ShellWindow::style();
}

void PopupWindow::apply() {
    if (!wanted()) {
        disconnect(m_click);
        const bool front = isVisible() && GetForegroundWindow() == hwnd();
        QQuickWindow::setVisible(false);
        if (front && m_before && IsWindow(m_before)) takeForeground(m_before);
        m_before = nullptr;
        return;
    }
    if (auto* parent = qobject_cast<QQuickWindow*>(m_anchor.window())) {
        if (transientParent() != parent) setTransientParent(parent);
        if (screen() != parent->screen()) setScreen(parent->screen());
    }
    create();
    if (const QRect rect = m_anchor.placed(m_implicit); rect != geometry()) setGeometry(rect);
    if (isVisible()) return;
    QQuickWindow::setVisible(true);
    style();
    if (!m_grab) return;
    m_before = GetForegroundWindow();
    activate();
    m_click = connect(Hooks::instance(), &Hooks::pressed, this, [this](QPoint at) {
        RECT rect;
        GetWindowRect(hwnd(), &rect);
        if (PtInRect(&rect, {at.x(), at.y()})) return;
        setWanted(false);
        Q_EMIT closed();
    });
}

void FocusGrab::setActive(bool active) {
    if (active == m_active) return;
    m_active = active;
    if (active) {
        m_click = connect(Hooks::instance(), &Hooks::pressed, this, [this](QPoint at) {
            for (QObject* object : std::as_const(m_windows)) {
                auto* window = qobject_cast<ShellWindow*>(object);
                RECT rect;
                if (window && window->isVisible() && GetWindowRect(window->hwnd(), &rect) && PtInRect(&rect, {at.x(), at.y()}) && window->takes({at.x(), at.y()})) return;
            }
            setActive(false);
            Q_EMIT cleared();
        });
    } else {
        disconnect(m_click);
    }
    Q_EMIT activeChanged();
}
