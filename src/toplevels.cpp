#include "toplevels.h"

#include <appmodel.h>
#include <dwmapi.h>
#include <initguid.h>
#include <propkey.h>
#include <propsys.h>
#include <propvarutil.h>
#include <shellapi.h>
#include <wrl/client.h>

#include "apps.h"

using Microsoft::WRL::ComPtr;

/// Of an app from a package, such as Windows Terminal. Its windows don't always say it themselves.
static QString packagedId(DWORD pid) {
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid);
    if (!process) return {};
    wchar_t id[APPLICATION_USER_MODEL_ID_MAX_LENGTH];
    UINT32 size = UINT32(std::size(id));
    const bool ok = GetApplicationUserModelId(process, &size, id) == ERROR_SUCCESS;
    CloseHandle(process);
    return ok ? QString::fromWCharArray(id) : QString();
}

static QString modelId(HWND window) {
    ComPtr<IPropertyStore> store;
    if (FAILED(SHGetPropertyStoreForWindow(window, IID_PPV_ARGS(&store)))) return {};
    PROPVARIANT value;
    PropVariantInit(&value);
    QString id;
    if (SUCCEEDED(store->GetValue(PKEY_AppUserModel_ID, &value)) && value.vt == VT_LPWSTR) id = QString::fromWCharArray(value.pwszVal);
    PropVariantClear(&value);
    return id;
}

Toplevel::Toplevel(HWND window, QObject* parent) : QObject(parent), m_window(window), m_pid(processOf(window)), m_path(processPath(m_pid)), m_rect(frameOf(window)) {
    m_appId = modelId(window);
    if (m_appId.isEmpty()) m_appId = packagedId(m_pid);
    if (m_appId.isEmpty()) m_appId = QFileInfo(m_path).completeBaseName();
    // The id of its entry in the start menu.
    if (m_appId.compare(u"explorer", Qt::CaseInsensitive) == 0) m_appId = QStringLiteral("Microsoft.Windows.Explorer");
    m_minimized = minimized();
    m_maximized = maximized();
    setTitle();
}

QString Toplevel::icon() const {
    // Store apps run in a host whose icon says nothing.
    return iconUrl(m_appId.contains(u'!') ? m_appId : m_path, {m_appId, m_path});
}

void Toplevel::setTitle() {
    wchar_t text[512];
    const QString title = QString::fromWCharArray(text, GetWindowTextW(m_window, text, 512));
    if (title == m_title) return;
    m_title = title;
    Q_EMIT titleChanged();
}

void Toplevel::setActivated(bool activated) {
    if (activated == m_activated) return;
    m_activated = activated;
    m_lastActive = qreal(QDateTime::currentMSecsSinceEpoch());
    Q_EMIT activatedChanged();
}

void Toplevel::setMoving(bool moving) {
    if (moving == m_moving) return;
    m_moving = moving;
    Q_EMIT movingChanged();
}

void Toplevel::setWorkspace(Workspace* workspace) {
    if (workspace == m_workspace) return;
    m_workspace = workspace;
    Q_EMIT workspaceChanged();
}

void Toplevel::refresh() {
    const RECT rect = frameOf(m_window);
    if (!EqualRect(&rect, &m_rect)) {
        m_rect = rect;
        Q_EMIT geometryChanged();
    }
    if (minimized() != m_minimized || maximized() != m_maximized) {
        m_minimized = minimized();
        m_maximized = maximized();
        Q_EMIT stateChanged();
    }
}

bool Toplevel::fullscreen() const {
    const ShellScreen* s = screen();
    if (!s || minimized()) return false;
    const RECT frame = frameOf(m_window), full = s->info().rcMonitor;
    // A maximized window is as large as the screen when nothing reserves space.
    const bool framed = (GetWindowLongPtrW(m_window, GWL_STYLE) & WS_CAPTION) == WS_CAPTION && !m_decoration;
    return !(framed && maximized()) && frame.left <= full.left && frame.top <= full.top && frame.right >= full.right && frame.bottom >= full.bottom;
}

QList<ShellScreen*> Toplevel::screens() const {
    QList<ShellScreen*> list;
    const QRect rect = geometry();
    for (ShellScreen* s : Screens::instance()->all())
        if (s->geometry().intersects(rect)) list.append(s);
    return list;
}

QRect Toplevel::geometry() const {
    RECT rect = frameOf(m_window);
    if (WINDOWPLACEMENT place{.length = sizeof place}; minimized() && GetWindowPlacement(m_window, &place)) {
        rect = place.rcNormalPosition;
        // Counted from the corner of the work area.
        MONITORINFO info{.cbSize = sizeof info};
        GetMonitorInfoW(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST), &info);
        OffsetRect(&rect, info.rcWork.left - info.rcMonitor.left, info.rcWork.top - info.rcMonitor.top);
        if (place.flags & WPF_RESTORETOMAXIMIZED) rect = info.rcWork;
    }
    return Screens::instance()->toLogical(rect);
}

void Toplevel::setGeometry(const QRect& rect) {
    if (minimized() || maximized()) ShowWindow(m_window, SW_RESTORE);
    RECT outer, frame = frameOf(m_window);
    GetWindowRect(m_window, &outer);
    const RECT to = Screens::instance()->toPhysical(rect);
    const int left = to.left - (frame.left - outer.left), top = to.top - (frame.top - outer.top);
    const int right = to.right + (outer.right - frame.right), bottom = to.bottom + (outer.bottom - frame.bottom);
    SetWindowPos(m_window, nullptr, left, top, right - left, bottom - top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS | SWP_NOOWNERZORDER | (resizable() ? 0 : SWP_NOSIZE));
}

void Toplevel::setAlwaysOnTop(bool on) {
    SetWindowPos(m_window, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    Q_EMIT styleChanged();
}

void Toplevel::setOpacity(qreal opacity) {
    opacity = qBound(0.0, opacity, 1.0);
    if (opacity == m_opacity) return;
    m_opacity = opacity;
    setExStyle(m_window, WS_EX_LAYERED, 0);
    SetLayeredWindowAttributes(m_window, 0, BYTE(opacity * 255 + 0.5), LWA_ALPHA);
    Q_EMIT styleChanged();
}

void Toplevel::setDecorated(bool on) {
    if (on == decorated()) return;
    const LONG_PTR style = GetWindowLongPtrW(m_window, GWL_STYLE);
    constexpr LONG_PTR frame = WS_CAPTION | WS_THICKFRAME;
    if (!on && !(style & frame)) return;
    SetWindowLongPtrW(m_window, GWL_STYLE, on ? style | m_decoration : style & ~frame);
    m_decoration = on ? 0 : style & frame;
    SetWindowPos(m_window, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    Q_EMIT styleChanged();
}

void Toplevel::paint(QColor& part, DWORD attribute, const QColor& color) {
    if (color == part) return;
    part = color;
    const COLORREF value = color.alpha() ? RGB(color.red(), color.green(), color.blue()) : DWMWA_COLOR_DEFAULT;
    DwmSetWindowAttribute(m_window, attribute, &value, sizeof value);
    Q_EMIT styleChanged();
}

void Toplevel::setCorners(Corners::Enum corners) {
    if (corners == m_corners) return;
    m_corners = corners;
    const DWORD value = corners == Corners::Square ? DWMWCP_DONOTROUND : corners == Corners::Round ? DWMWCP_ROUND : DWMWCP_ROUNDSMALL;
    DwmSetWindowAttribute(m_window, DWMWA_WINDOW_CORNER_PREFERENCE, &value, sizeof value);
    Q_EMIT styleChanged();
}

void Toplevel::restore() {
    setDecorated(true);
    setOpacity(1);
    for (auto set : {&Toplevel::setBorderColor, &Toplevel::setTitleBarColor, &Toplevel::setTitleTextColor}) (this->*set)(QColor(0, 0, 0, 0));
    if (m_corners != Corners::Round) setCorners(Corners::Round);
}

void Toplevel::activate() {
    if (minimized()) ShowWindowAsync(m_window, SW_RESTORE);
    takeForeground(m_window);
}

void Toplevel::kill() {
    if (HANDLE process = OpenProcess(PROCESS_TERMINATE, false, m_pid)) {
        TerminateProcess(process, 1);
        CloseHandle(process);
    }
}

void Toplevel::moveToWorkspace(Workspace* workspace) {
    if (workspace) Workspaces::instance()->move(m_window, workspace);
}

// ToplevelManager

static ToplevelManager* manager = nullptr;

static bool isShown(HWND window) {
    if (!IsWindowVisible(window) || GetAncestor(window, GA_ROOT) != window || !GetWindowTextLengthW(window)) return false;
    DWORD cloaked = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
    // The shell hides windows of other desktops, and apps it has put to sleep.
    return !cloaked || (cloaked == DWM_CLOAKED_SHELL && !Workspaces::instance()->isCurrent(window));
}

/// Whether Alt+Tab has it while it's shown.
static bool isListed(HWND window) {
    const auto ex = DWORD(GetWindowLongPtrW(window, GWL_EXSTYLE));
    if (!(ex & WS_EX_APPWINDOW)) {
        if (ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) return false;
        // A dialog belongs to its owner, unless that one is hidden.
        if (const HWND owner = GetWindow(window, GW_OWNER); owner && IsWindowVisible(owner)) return false;
    }
    static const QStringList never{"Progman", "WorkerW", "Shell_TrayWnd", "Shell_SecondaryTrayWnd", "Windows.UI.Core.CoreWindow", "XamlExplorerHostIslandWindow"};
    return !never.contains(className(window));
}

ToplevelManager::ToplevelManager() {
    manager = this;
    m_fullscreen.setSingleShot(true);
    m_fullscreen.setInterval(40);
    connect(&m_fullscreen, &QTimer::timeout, this, &ToplevelManager::fullscreens);
    connect(Screens::instance(), &Screens::changed, &m_fullscreen, qOverload<>(&QTimer::start));
    considerAll();
    front(GetForegroundWindow());
    m_fullscreen.start();

    static const QPair<DWORD, DWORD> ranges[] = {
        {EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND}, {EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND}, {EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND},
        {EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE}, {EVENT_OBJECT_NAMECHANGE, EVENT_OBJECT_NAMECHANGE}, {EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED}};
    for (const auto& [from, to] : ranges) SetWinEventHook(from, to, nullptr, heard, 0, 0, WINEVENT_OUTOFCONTEXT);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        for (Toplevel* t : std::as_const(m_known)) t->restore();
    });
}

void CALLBACK ToplevelManager::heard(HWINEVENTHOOK hook, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD) {
    // Carets and scroll bars move all the time.
    if (!window || object != OBJID_WINDOW || child != CHILDID_SELF) return;
    // Windows of one thread hear each other.
    if (const Toplevel* known = manager->find(window); event == EVENT_OBJECT_LOCATIONCHANGE && (!known || known->m_moves != hook)) return;
    manager->handle(event, window);
}

void ToplevelManager::handle(DWORD event, HWND window) {
    Toplevel* known = find(window);
    switch (event) {
    case EVENT_SYSTEM_FOREGROUND:
        if (!known) consider(window);
        front(window);
        m_fullscreen.start();
        break;
    case EVENT_OBJECT_DESTROY: drop(window); break;
    case EVENT_OBJECT_SHOW:
    case EVENT_OBJECT_UNCLOAKED:
    case EVENT_OBJECT_NAMECHANGE:
        if (!known) consider(window);
        else if (event == EVENT_OBJECT_NAMECHANGE) known->setTitle();
        else known->setWorkspace(Workspaces::instance()->of(window));
        break;
    case EVENT_OBJECT_HIDE:
    case EVENT_OBJECT_CLOAKED:
        if (!known) break;
        if (!isShown(window) || !(isListed(window) || isOverlay(known))) drop(window);
        else known->setWorkspace(Workspaces::instance()->of(window));
        m_fullscreen.start();
        break;
    case EVENT_SYSTEM_MOVESIZESTART:
    case EVENT_SYSTEM_MOVESIZEEND:
        if (known) known->setMoving(event == EVENT_SYSTEM_MOVESIZESTART);
        break;
    default:
        if (!known) break;
        known->refresh();
        m_fullscreen.start();
    }
}

void ToplevelManager::setOverlays(const QStringList& programs) {
    if (programs == m_overlays) return;
    m_overlays = programs;
    Q_EMIT overlaysChanged();
    // Those that are in the wrong list now.
    const QList known = m_known.values();
    for (Toplevel* t : known)
        if (isOverlay(t) == m_model.values().contains(t)) drop(t->hwnd());
    considerAll();
    front(GetForegroundWindow());
}

bool ToplevelManager::isOverlay(const QString& path, const QString& appId) const {
    return std::any_of(m_overlays.begin(), m_overlays.end(), [&](const QString& name) {
        for (const QString& own : {path, appId, QFileInfo(path).fileName(), QFileInfo(path).completeBaseName()})
            if (!own.isEmpty() && own.compare(name, Qt::CaseInsensitive) == 0) return true;
        return false;
    });
}

void ToplevelManager::considerAll() {
    EnumWindows([](HWND window, LPARAM self) -> BOOL {
        reinterpret_cast<ToplevelManager*>(self)->consider(window);
        return true;
    }, LPARAM(this));
}

void ToplevelManager::consider(HWND window) {
    if (find(window) || !isShown(window)) return;
    if (!isListed(window)) {
        // A window that can't have the keyboard only does work behind the scenes. Alula has one, and closing it breaks Alula.
        if (m_overlays.isEmpty() || GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_NOACTIVATE) return;
        if (!isOverlay(processPath(processOf(window)), {})) return;
    }
    auto* toplevel = new Toplevel(window, this);
    toplevel->setWorkspace(Workspaces::instance()->of(window));
    // Asking Windows about it lets other events in. They may have added it already, or it's gone again.
    if (!isShown(window) || find(window)) {
        delete toplevel;
        return;
    }
    m_known.insert(window, toplevel);
    // From all threads at once it would come with every step of the mouse too.
    toplevel->m_moves = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr, heard, 0, GetWindowThreadProcessId(window, nullptr), WINEVENT_OUTOFCONTEXT);
    (isOverlay(toplevel) ? m_overlayModel : m_model).append(toplevel);
}

void ToplevelManager::drop(HWND window) {
    Toplevel* toplevel = m_known.take(window);
    if (!toplevel) return;
    UnhookWinEvent(toplevel->m_moves);
    if (m_active == toplevel) {
        m_active = nullptr;
        Q_EMIT activeToplevelChanged();
    }
    m_model.remove(toplevel);
    m_overlayModel.remove(toplevel);
    Q_EMIT toplevel->closed();
    // Views may still animate it away.
    QTimer::singleShot(2000, toplevel, &QObject::deleteLater);
    m_fullscreen.start();
}

void ToplevelManager::front(HWND window) {
    Toplevel* next = find(window);
    if (next ? isOverlay(next) : processOf(window) == GetCurrentProcessId()) return;
    if (next == m_active) return;
    if (m_active) m_active->setActivated(false);
    m_active = next;
    if (next) next->setActivated(true);
    Q_EMIT activeToplevelChanged();
}

void ToplevelManager::fullscreens() {
    // The frontmost window of each screen counts, whichever has the keyboard.
    QSet<ShellScreen*> seen, covered;
    for (HWND window = GetTopWindow(nullptr); window; window = GetWindow(window, GW_HWNDNEXT)) {
        const Toplevel* toplevel = find(window);
        if (!toplevel || toplevel->minimized() || isOverlay(toplevel)) continue;
        DWORD cloaked = 0;
        DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
        ShellScreen* screen = toplevel->screen();
        if (cloaked || !screen || seen.contains(screen)) continue;
        seen.insert(screen);
        if (toplevel->fullscreen()) covered.insert(screen);
    }
    for (ShellScreen* screen : Screens::instance()->all()) screen->setFullscreen(covered.contains(screen));
}

void ToplevelManager::refreshWorkspaces() {
    for (auto it = m_known.cbegin(); it != m_known.cend(); ++it) (*it)->setWorkspace(Workspaces::instance()->of(it.key()));
}
