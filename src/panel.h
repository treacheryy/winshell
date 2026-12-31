#pragma once
#include "window.h"

/// Auto reserves the size of the panel, Normal what `exclusiveZone` says, Ignore nothing and also covers what others reserved.
namespace ExclusionMode {
Q_NAMESPACE
QML_ELEMENT
enum Enum { Normal, Ignore, Auto };
Q_ENUM_NS(Enum)
}

/// Background and Bottom are under all windows. Top is over them except for fullscreen ones, Overlay over everything.
namespace Layer {
Q_NAMESPACE
QML_ELEMENT
enum Enum { Background, Bottom, Top, Overlay };
Q_ENUM_NS(Enum)
}

/// Exclusive takes the keyboard when the panel opens and gives it back when it closes. OnDemand takes it with a click.
namespace KeyboardFocus {
Q_NAMESPACE
QML_ELEMENT
enum Enum { None, OnDemand, Exclusive };
Q_ENUM_NS(Enum)
}

/// How a panel comes and goes. Slide moves it in from the edge it sticks to, or from the bottom if there is none.
namespace PanelMotion {
Q_NAMESPACE
QML_ELEMENT
enum Enum { None, Fade, Pop, Slide };
Q_ENUM_NS(Enum)
}

namespace motion {
/// 0 is gone, 1 is in place.
struct Pose {
    qreal place = 0, opacity = 0;
};
static constexpr int LENGTH = 270;
/// The pose some milliseconds after it left another one.
Pose after(qreal ms, const Pose& from, bool arriving);
}

/// A window that sticks to the edges of a screen.
class PanelWindow : public ShellWindow {
    Q_OBJECT
    QML_ELEMENT
    /// Opposite edges stretch it between them.
    Q_PROPERTY(Anchors anchors READ anchors WRITE setAnchors NOTIFY placementChanged)
    Q_PROPERTY(Margins margins READ margins WRITE setMargins NOTIFY placementChanged)
    /// Pixels other windows stay out of, with ExclusionMode.Normal.
    Q_PROPERTY(int exclusiveZone READ exclusiveZone WRITE setExclusiveZone NOTIFY placementChanged)
    Q_PROPERTY(ExclusionMode::Enum exclusionMode READ exclusionMode WRITE setExclusionMode NOTIFY placementChanged)
    Q_PROPERTY(Layer::Enum layer READ layer WRITE setLayer NOTIFY layerChanged)
    Q_PROPERTY(bool aboveWindows READ aboveWindows WRITE setAboveWindows NOTIFY layerChanged)
    Q_PROPERTY(KeyboardFocus::Enum keyboardFocus READ keyboardFocus WRITE setKeyboardFocus NOTIFY keyboardFocusChanged)
    Q_PROPERTY(bool focusable READ takesFocus WRITE setFocusable NOTIFY keyboardFocusChanged)
    /// `backingWindowVisible` stays true until it has moved away.
    Q_PROPERTY(PanelMotion::Enum motion MEMBER m_motion NOTIFY motionChanged)

public:
    PanelWindow();
    ~PanelWindow() override;
    Anchors anchors() const { return m_anchors; }
    void setAnchors(const Anchors& anchors);
    Margins margins() const { return m_margins; }
    void setMargins(const Margins& margins);
    int exclusiveZone() const { return m_zone; }
    void setExclusiveZone(int zone);
    ExclusionMode::Enum exclusionMode() const { return m_mode; }
    void setExclusionMode(ExclusionMode::Enum mode);
    Layer::Enum layer() const { return m_layer; }
    void setLayer(Layer::Enum layer);
    bool aboveWindows() const { return m_layer >= Layer::Top; }
    void setAboveWindows(bool above) { setLayer(above ? Layer::Top : Layer::Bottom); }
    KeyboardFocus::Enum keyboardFocus() const { return m_focus; }
    void setKeyboardFocus(KeyboardFocus::Enum focus);
    bool takesFocus() const override { return m_focus != KeyboardFocus::None; }
    void setFocusable(bool on) { setKeyboardFocus(on ? KeyboardFocus::OnDemand : KeyboardFocus::None); }

Q_SIGNALS:
    void placementChanged();
    void layerChanged();
    void keyboardFocusChanged();
    void motionChanged();

protected:
    void apply() override;
    void style() override;
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override;

private:
    friend class PanelLayout;
    void update();
    void showAt(const QRect& rect);
    void hideNow();
    void restack();
    void move();
    void step();
    void pose(const motion::Pose& pose);
    Anchors m_anchors;
    Margins m_margins;
    int m_zone = 0;
    ExclusionMode::Enum m_mode = ExclusionMode::Auto;
    Layer::Enum m_layer = Layer::Top;
    KeyboardFocus::Enum m_focus = KeyboardFocus::None;
    HWND m_before = nullptr;
    bool m_stacking = false;
    PanelMotion::Enum m_motion = PanelMotion::None;
    QVariantAnimation m_run;
    QElapsedTimer m_since;
    motion::Pose m_pose, m_from;
    bool m_leaving = false;
};

namespace layout {
enum Edge { Left, Top, Right, Bottom };

struct Panel {
    Anchors anchors;
    Margins margins;
    QSize size;
    /// Negative covers what others reserved.
    int zone = 0;
};
/// The edge a panel can reserve space at, or -1.
int edgeOf(const Anchors& anchors);
QRect place(const Panel& panel, const QRect& area);
}

/// Gives the panels of each screen their place and reserves space for them.
class PanelLayout : public QObject {
    Q_OBJECT
public:
    static PanelLayout* instance();
    void add(PanelWindow* panel) { m_panels.append(panel); }
    void remove(PanelWindow* panel);
    void schedule();

private:
    PanelLayout();
    void apply();
    /// Returns how much of the edge others have, in physical pixels.
    int reserve(ShellScreen* screen, layout::Edge edge, int length);
    void release(HWND bar);
    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM w, LPARAM l);

    struct Strip {
        HMONITOR monitor;
        layout::Edge edge;
        HWND window;
        RECT rect;
        int length;
        QElapsedTimer since = {};
        int tries = 0;
    };
    QList<PanelWindow*> m_panels;
    QList<Strip> m_strips;
    QTimer m_timer;
};
