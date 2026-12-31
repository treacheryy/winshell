#pragma once
#include "native.h"
#include "screens.h"
#include "types.h"

class ShellWindowAttached;

/// What Windows draws behind a window.
namespace Backdrop {
Q_NAMESPACE
QML_ELEMENT
enum Enum { None, Blur, Acrylic, Mica, MicaAlt };
Q_ENUM_NS(Enum)
}

/// Rounding done by Windows.
namespace Corners {
Q_NAMESPACE
QML_ELEMENT
enum Enum { Square, SmallRound, Round };
Q_ENUM_NS(Enum)
}

/// What all windows share.
class ShellWindow : public QQuickWindow, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_NAMED_ELEMENT(QsWindow)
    QML_UNCREATABLE("Use PanelWindow, FloatingWindow or PopupWindow")
    QML_ATTACHED(ShellWindowAttached)
    Q_PROPERTY(bool visible READ wanted WRITE setWanted NOTIFY wantedChanged OVERRIDE)
    Q_PROPERTY(bool backingWindowVisible READ isVisible NOTIFY backingWindowVisibleChanged)
    Q_PROPERTY(int implicitWidth READ implicitWidth WRITE setImplicitWidth NOTIFY implicitSizeChanged)
    Q_PROPERTY(int implicitHeight READ implicitHeight WRITE setImplicitHeight NOTIFY implicitSizeChanged)
    Q_PROPERTY(ShellScreen* screen READ shellScreen WRITE setShellScreen NOTIFY shellScreenChanged)
    /// Clicks outside of it reach the window behind. All of the window takes them without one.
    Q_PROPERTY(Region* mask READ mask WRITE setMask NOTIFY maskChanged)
    /// Drawn by Windows behind the whole window, to be seen through a transparent `color`.
    Q_PROPERTY(Backdrop::Enum backdrop READ backdrop WRITE setBackdrop NOTIFY backdropChanged)
    /// Colour over the blur of a Blur or Acrylic backdrop.
    Q_PROPERTY(QColor backdropColor READ backdropColor WRITE setBackdropColor NOTIFY backdropChanged)
    /// Round corners from Windows, which also cut the backdrop.
    Q_PROPERTY(Corners::Enum corners READ corners WRITE setCorners NOTIFY cornersChanged)

public:
    ShellWindow();
    ~ShellWindow() override;
    static ShellWindowAttached* qmlAttachedProperties(QObject* object);

    bool wanted() const { return m_wanted; }
    void setWanted(bool wanted);
    int implicitWidth() const { return m_implicit.width(); }
    void setImplicitWidth(int width);
    int implicitHeight() const { return m_implicit.height(); }
    void setImplicitHeight(int height);
    ShellScreen* shellScreen() const;
    void setShellScreen(ShellScreen* screen);
    Region* mask() const { return m_mask; }
    void setMask(Region* mask);
    Backdrop::Enum backdrop() const { return m_backdrop; }
    void setBackdrop(Backdrop::Enum backdrop);
    QColor backdropColor() const { return m_backdropColor; }
    void setBackdropColor(const QColor& color);
    Corners::Enum corners() const { return m_corners; }
    void setCorners(Corners::Enum corners);

    HWND hwnd() { return reinterpret_cast<HWND>(winId()); }
    bool isComplete() const { return m_complete; }
    /// Whether a point in physical screen pixels hits something.
    bool takes(POINT at);

    Q_INVOKABLE QPointF itemPosition(QQuickItem* item) const { return item ? item->mapToScene({0, 0}) : QPointF(); }
    Q_INVOKABLE QRectF itemRect(QQuickItem* item) const { return item ? item->mapRectToScene({0, 0, item->width(), item->height()}) : QRectF(); }
    /// From the coordinates of an item to those of its window.
    Q_INVOKABLE QPointF mapFromItem(QQuickItem* item, const QPointF& at) const { return item ? item->mapToScene(at) : at; }
    Q_INVOKABLE QPointF mapFromItem(QQuickItem* item, qreal x, qreal y) const { return mapFromItem(item, QPointF(x, y)); }
    Q_INVOKABLE QRectF mapFromItem(QQuickItem* item, const QRectF& area) const { return item ? item->mapRectToScene(area) : area; }
    Q_INVOKABLE QRectF mapFromItem(QQuickItem* item, qreal x, qreal y, qreal width, qreal height) const { return mapFromItem(item, QRectF(x, y, width, height)); }
    /// Brings it to the front and gives it the keyboard.
    Q_INVOKABLE void activate() { takeForeground(hwnd()); }

    void classBegin() override {}
    void componentComplete() override;

Q_SIGNALS:
    void wantedChanged();
    void backingWindowVisibleChanged();
    void implicitSizeChanged();
    void shellScreenChanged();
    void maskChanged();
    void backdropChanged();
    void cornersChanged();
    void closed();

protected:
    /// Shows or hides it and puts it in its place.
    virtual void apply() = 0;
    virtual bool takesFocus() const { return true; }
    /// Again whenever Windows or Qt made the window anew.
    virtual void style();
    void place(const QRect& rect);
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override;
    bool event(QEvent* event) override;
    QSize m_implicit{100, 100};

private:
    friend class PassThrough;
    QPointer<ShellScreen> m_screen;
    QPointer<Region> m_mask;
    Backdrop::Enum m_backdrop = Backdrop::None;
    Corners::Enum m_corners = Corners::Square;
    QColor m_backdropColor{0, 0, 0, 0};
    bool m_wanted = true, m_complete = false;
};

/// `QsWindow.window` in any item.
class ShellWindowAttached : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QObject* window READ window NOTIFY windowChanged)
    Q_PROPERTY(QQuickItem* contentItem READ contentItem NOTIFY windowChanged)

public:
    explicit ShellWindowAttached(QObject* object);
    QObject* window() const;
    QQuickItem* contentItem() const;
    Q_INVOKABLE QPointF itemPosition(QQuickItem* item) const { return item ? item->mapToScene({0, 0}) : QPointF(); }
    Q_INVOKABLE QRectF itemRect(QQuickItem* item) const { return item ? item->mapRectToScene({0, 0, item->width(), item->height()}) : QRectF(); }
    /// From the coordinates of an item to those of its window.
    Q_INVOKABLE QPointF mapFromItem(QQuickItem* item, const QPointF& at) const { return item ? item->mapToScene(at) : at; }
    Q_INVOKABLE QPointF mapFromItem(QQuickItem* item, qreal x, qreal y) const { return mapFromItem(item, QPointF(x, y)); }
    Q_INVOKABLE QRectF mapFromItem(QQuickItem* item, const QRectF& area) const { return item ? item->mapRectToScene(area) : area; }
    Q_INVOKABLE QRectF mapFromItem(QQuickItem* item, qreal x, qreal y, qreal width, qreal height) const { return mapFromItem(item, QRectF(x, y, width, height)); }

Q_SIGNALS:
    void windowChanged();
};

/// An ordinary window with a title bar and a place in the taskbar.
class FloatingWindow : public ShellWindow {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QSize minimumSize READ minimumSize WRITE setMinimumSize NOTIFY minimumSizeChanged)
    Q_PROPERTY(QSize maximumSize READ maximumSize WRITE setMaximumSize NOTIFY maximumSizeChanged)
    Q_PROPERTY(bool minimized READ minimized WRITE setMinimized NOTIFY stateChanged)
    Q_PROPERTY(bool maximized READ maximized WRITE setMaximized NOTIFY stateChanged)
    Q_PROPERTY(bool fullscreen READ fullscreen WRITE setFullscreen NOTIFY stateChanged)
    /// false draws the content under the title bar, only the three buttons stay.
    Q_PROPERTY(bool titleBar READ titleBar WRITE setTitleBar NOTIFY titleBarChanged)
    /// The three of them in the title bar.
    Q_PROPERTY(bool buttons READ buttons WRITE setButtons NOTIFY buttonsChanged)

public:
    FloatingWindow();
    bool minimized() const { return windowStates() & Qt::WindowMinimized; }
    void setMinimized(bool on) { state(Qt::WindowMinimized, on); }
    bool maximized() const { return windowStates() & Qt::WindowMaximized; }
    void setMaximized(bool on) { state(Qt::WindowMaximized, on); }
    bool fullscreen() const { return windowStates() & Qt::WindowFullScreen; }
    void setFullscreen(bool on) { state(Qt::WindowFullScreen, on); }
    bool titleBar() const { return !(flags() & Qt::ExpandedClientAreaHint); }
    void setTitleBar(bool on);
    bool buttons() const { return !(flags() & Qt::CustomizeWindowHint); }
    void setButtons(bool on);

Q_SIGNALS:
    void minimumSizeChanged();
    void maximumSizeChanged();
    void stateChanged();
    void titleBarChanged();
    void buttonsChanged();

protected:
    void apply() override;
    void style() override;

private:
    void state(Qt::WindowState state, bool on) { setWindowStates(windowStates().setFlag(state, on)); }
    bool m_placed = false;
};
