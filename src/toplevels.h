#pragma once
#include <dwmapi.h>

#include "model.h"
#include "native.h"
#include "screens.h"
#include "window.h"
#include "workspaces.h"

/// A window of any program.
class Toplevel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("In ToplevelManager.toplevels")
    /// The app id Windows groups it by, or the name of its program.
    Q_PROPERTY(QString appId READ appId CONSTANT)
    Q_PROPERTY(QString path READ path CONSTANT)
    Q_PROPERTY(int processId READ processId CONSTANT)
    Q_PROPERTY(qint64 handle READ handleNumber CONSTANT)
    Q_PROPERTY(QString icon READ icon CONSTANT)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(bool activated READ activated NOTIFY activatedChanged)
    /// Milliseconds since 1970, for the order of Alt+Tab.
    Q_PROPERTY(qreal lastActive READ lastActive NOTIFY activatedChanged)
    Q_PROPERTY(bool minimized READ minimized WRITE setMinimized NOTIFY stateChanged)
    Q_PROPERTY(bool maximized READ maximized WRITE setMaximized NOTIFY stateChanged)
    Q_PROPERTY(bool fullscreen READ fullscreen NOTIFY stateChanged)
    Q_PROPERTY(bool resizable READ resizable CONSTANT)
    /// In the coordinates of the screens, without the invisible borders. Writing it moves the window.
    Q_PROPERTY(QRect geometry READ geometry WRITE setGeometry NOTIFY geometryChanged)
    /// Someone drags or resizes it right now.
    Q_PROPERTY(bool moving READ moving NOTIFY movingChanged)
    Q_PROPERTY(ShellScreen* screen READ screen NOTIFY geometryChanged)
    Q_PROPERTY(QList<ShellScreen*> screens READ screens NOTIFY geometryChanged)
    Q_PROPERTY(Workspace* workspace READ workspace NOTIFY workspaceChanged)
    Q_PROPERTY(bool alwaysOnTop READ alwaysOnTop WRITE setAlwaysOnTop NOTIFY styleChanged)
    Q_PROPERTY(qreal opacity READ opacity WRITE setOpacity NOTIFY styleChanged)
    /// false takes away the title bar and the border. It comes back when the shell ends.
    Q_PROPERTY(bool decorated READ decorated WRITE setDecorated NOTIFY styleChanged)
    /// Transparent is the colour Windows picks.
    Q_PROPERTY(QColor borderColor READ borderColor WRITE setBorderColor NOTIFY styleChanged)
    /// Only seen on programs that leave their title bar to Windows.
    Q_PROPERTY(QColor titleBarColor READ titleBarColor WRITE setTitleBarColor NOTIFY styleChanged)
    Q_PROPERTY(QColor titleTextColor READ titleTextColor WRITE setTitleTextColor NOTIFY styleChanged)
    Q_PROPERTY(Corners::Enum corners READ corners WRITE setCorners NOTIFY styleChanged)

public:
    Toplevel(HWND window, QObject* parent);
    HWND hwnd() const { return m_window; }
    qint64 handleNumber() const { return qint64(m_window); }
    QString appId() const { return m_appId; }
    QString path() const { return m_path; }
    int processId() const { return int(m_pid); }
    QString icon() const;
    QString title() const { return m_title; }
    bool activated() const { return m_activated; }
    qreal lastActive() const { return m_lastActive; }
    bool minimized() const { return IsIconic(m_window); }
    void setMinimized(bool on) { ShowWindowAsync(m_window, on ? SW_MINIMIZE : SW_RESTORE); }
    bool maximized() const { return IsZoomed(m_window); }
    void setMaximized(bool on) { ShowWindowAsync(m_window, on ? SW_MAXIMIZE : SW_RESTORE); }
    bool fullscreen() const;
    bool resizable() const { return GetWindowLongPtrW(m_window, GWL_STYLE) & WS_THICKFRAME; }
    /// Where it comes back to while it's minimized.
    QRect geometry() const;
    void setGeometry(const QRect& rect);
    bool moving() const { return m_moving; }
    ShellScreen* screen() const { return Screens::instance()->find(MonitorFromWindow(m_window, MONITOR_DEFAULTTONEAREST)); }
    QList<ShellScreen*> screens() const;
    Workspace* workspace() const { return m_workspace; }
    void setWorkspace(Workspace* workspace);
    bool alwaysOnTop() const { return GetWindowLongPtrW(m_window, GWL_EXSTYLE) & WS_EX_TOPMOST; }
    void setAlwaysOnTop(bool on);
    qreal opacity() const { return m_opacity; }
    void setOpacity(qreal opacity);
    bool decorated() const { return !m_decoration; }
    void setDecorated(bool on);
    QColor borderColor() const { return m_borderColor; }
    void setBorderColor(const QColor& color) { paint(m_borderColor, DWMWA_BORDER_COLOR, color); }
    QColor titleBarColor() const { return m_barColor; }
    void setTitleBarColor(const QColor& color) { paint(m_barColor, DWMWA_CAPTION_COLOR, color); }
    QColor titleTextColor() const { return m_textColor; }
    void setTitleTextColor(const QColor& color) { paint(m_textColor, DWMWA_TEXT_COLOR, color); }
    Corners::Enum corners() const { return m_corners; }
    void setCorners(Corners::Enum corners);

    Q_INVOKABLE void activate();
    /// Asks it to close, it may ask back.
    Q_INVOKABLE void close() { PostMessageW(m_window, WM_CLOSE, 0, 0); }
    /// Ends its program.
    Q_INVOKABLE void kill();
    Q_INVOKABLE void moveToWorkspace(Workspace* workspace);

    /// What the scripts changed about it.
    void restore();
    void refresh();
    void setTitle();
    void setActivated(bool activated);
    void setMoving(bool moving);

Q_SIGNALS:
    void titleChanged();
    void activatedChanged();
    void stateChanged();
    void geometryChanged();
    void movingChanged();
    void workspaceChanged();
    void styleChanged();
    void closed();

private:
    friend class ToplevelManager;
    void paint(QColor& part, DWORD attribute, const QColor& color);
    HWND m_window;
    HWINEVENTHOOK m_moves = nullptr;
    DWORD m_pid;
    QString m_appId, m_path, m_title;
    QPointer<Workspace> m_workspace;
    RECT m_rect{};
    qreal m_lastActive = 0, m_opacity = 1;
    LONG_PTR m_decoration = 0;
    QColor m_borderColor{0, 0, 0, 0}, m_barColor{0, 0, 0, 0}, m_textColor{0, 0, 0, 0};
    Corners::Enum m_corners = Corners::Round;
    bool m_activated = false, m_moving = false, m_minimized = false, m_maximized = false;
};

/// The windows Alt+Tab would show.
class ToplevelManager : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    SHARED_SINGLETON(ToplevelManager)
    Q_PROPERTY(ObjectModel* toplevels READ toplevels CONSTANT)
    /// Null for the desktop. A panel of the shell with the keyboard leaves it as it is.
    Q_PROPERTY(Toplevel* activeToplevel READ activeToplevel NOTIFY activeToplevelChanged)
    /// Programs that are no work of their own, such as a launcher, by app id, path or file name. The two above leave them out.
    Q_PROPERTY(QStringList overlays READ overlays WRITE setOverlays NOTIFY overlaysChanged)
    /// The windows of those programs, also ones that Alt+Tab wouldn't show.
    Q_PROPERTY(ObjectModel* overlayToplevels READ overlayToplevels CONSTANT)

public:
    ObjectModel* toplevels() { return &m_model; }
    ObjectModel* overlayToplevels() { return &m_overlayModel; }
    QStringList overlays() const { return m_overlays; }
    void setOverlays(const QStringList& programs);
    Toplevel* activeToplevel() const { return m_active; }
    Toplevel* find(HWND window) const { return m_known.value(window); }
    void refreshWorkspaces();

Q_SIGNALS:
    void activeToplevelChanged();
    void overlaysChanged();

private:
    static void CALLBACK heard(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD);
    void handle(DWORD event, HWND window);
    void considerAll();
    void consider(HWND window);
    bool isOverlay(const QString& path, const QString& appId) const;
    bool isOverlay(const Toplevel* toplevel) const { return isOverlay(toplevel->path(), toplevel->appId()); }
    void drop(HWND window);
    void front(HWND window);
    void fullscreens();
    ObjectModel m_model, m_overlayModel;
    QStringList m_overlays;
    QHash<HWND, Toplevel*> m_known;
    QPointer<Toplevel> m_active;
    QTimer m_fullscreen;
};
