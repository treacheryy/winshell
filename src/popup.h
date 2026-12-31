#pragma once
#include "window.h"

/// What a popup may do to stay on the screen.
namespace PopupAdjustment {
Q_NAMESPACE
QML_ELEMENT
enum Enum { None = 0, SlideX = 1, SlideY = 2, Slide = 3, FlipX = 4, FlipY = 8, Flip = 12, ResizeX = 16, ResizeY = 32, Resize = 48, All = 63 };
Q_ENUM_NS(Enum)
}

class PopupAnchor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Part of PopupWindow")
    Q_PROPERTY(QObject* window READ window WRITE setWindow NOTIFY changed)
    /// Follows this item, in place of `rect`.
    Q_PROPERTY(QQuickItem* item READ item WRITE setItem NOTIFY changed)
    Q_PROPERTY(QRectF rect MEMBER m_rect NOTIFY changed)
    Q_PROPERTY(Margins margins MEMBER m_margins NOTIFY changed)
    /// The point of the rectangle it hangs from.
    Q_PROPERTY(edges::Flags edges MEMBER m_edges NOTIFY changed)
    /// Where it grows from there.
    Q_PROPERTY(edges::Flags gravity MEMBER m_gravity NOTIFY changed)
    Q_PROPERTY(int adjustment MEMBER m_adjustment NOTIFY changed)

public:
    using QObject::QObject;
    QObject* window() const;
    void setWindow(QObject* window);
    QQuickItem* item() const { return m_item; }
    void setItem(QQuickItem* item);
    /// In the coordinates of the screens.
    QRect placed(const QSize& size) const;
    static QRect placed(const QRectF& anchor, const QSize& size, edges::Flags edges, edges::Flags gravity, int adjustment, const QRect& bounds);
    Q_INVOKABLE void updateAnchor() { Q_EMIT changed(); }

Q_SIGNALS:
    void changed();

private:
    void follow();
    QPointer<QQuickWindow> m_window, m_followed;
    QPointer<QQuickItem> m_item;
    QRectF m_rect;
    Margins m_margins;
    edges::Flags m_edges = edges::Top | edges::Left;
    edges::Flags m_gravity = edges::Bottom | edges::Right;
    int m_adjustment = PopupAdjustment::Slide;
};

/// A window next to a part of another one, such as a menu or a tooltip.
class PopupWindow : public ShellWindow {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(PopupAnchor* anchor READ anchor CONSTANT)
    /// Takes the keyboard, and closes with a click anywhere else.
    Q_PROPERTY(bool grabFocus READ takesFocus WRITE setGrabFocus NOTIFY grabFocusChanged)

public:
    PopupWindow();
    PopupAnchor* anchor() { return &m_anchor; }
    bool takesFocus() const override { return m_grab; }
    void setGrabFocus(bool grab);

Q_SIGNALS:
    void grabFocusChanged();

protected:
    void apply() override;
    void style() override;

private:
    PopupAnchor m_anchor;
    bool m_grab = false;
    HWND m_before = nullptr;
    QMetaObject::Connection m_click;
};

/// Tells when the mouse is pressed outside of some windows.
class FocusGrab : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QList<QObject*> windows MEMBER m_windows NOTIFY windowsChanged)

public:
    using QObject::QObject;
    ~FocusGrab() override { setActive(false); }
    bool active() const { return m_active; }
    void setActive(bool active);

Q_SIGNALS:
    void activeChanged();
    void windowsChanged();
    void cleared();

private:
    QList<QObject*> m_windows;
    QMetaObject::Connection m_click;
    bool m_active = false;
};
