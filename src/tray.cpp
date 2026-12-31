#include "tray.h"

#include <shellapi.h>

#include "apps.h"
#include "icons.h"
#include "system.h"

/// What Shell_NotifyIcon sends to the window called Shell_TrayWnd. Handles are 32 bits wide in every program.
struct TrayMessage {
    DWORD signature;
    DWORD message;
    DWORD size;
    DWORD window;
    UINT uid;
    UINT flags;
    UINT callback;
    DWORD icon;
    WCHAR tip[128];
    DWORD state;
    DWORD stateMask;
    WCHAR info[256];
    UINT version;
    WCHAR infoTitle[64];
    DWORD infoFlags;
    GUID guid;
    DWORD balloonIcon;
};

QHash<QString, QImage> TrayImageProvider::images;

QImage TrayImageProvider::requestImage(const QString& id, QSize* size, const QSize&) {
    const QImage image = images.value(id.section(u'/', 0, 0));
    if (size) *size = image.size();
    return image;
}

/// Programs find the tray by the class of its window and take the topmost one. This one stays above that of Explorer,
/// notes what comes in and hands everything on. It has a thread of its own so no program waits for the shell.
class TrayHost {
public:
    static void run() {
        const HINSTANCE module = GetModuleHandleW(nullptr);
        for (const wchar_t* name : {L"Shell_TrayWnd", L"TrayNotifyWnd"}) {
            WNDCLASSW type{};
            type.lpfnWndProc = proc;
            type.hInstance = module;
            type.lpszClassName = name;
            RegisterClassW(&type);
        }
        const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"Shell_TrayWnd", L"", WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 0, 0, nullptr, nullptr, module, nullptr);
        CreateWindowExW(0, L"TrayNotifyWnd", L"", WS_CHILD, 0, 0, 0, 0, window, nullptr, module, nullptr);
        s_window = window;
        for (const UINT message : {UINT(WM_COPYDATA), UINT(WM_ACTIVATEAPP), UINT(WM_COMMAND), UINT(WM_USER + 372)}) ChangeWindowMessageFilterEx(window, message, MSGFLT_ALLOW, nullptr);
        raise(window);
        SetTimer(window, 1, 200, nullptr);
        // Makes every program add its icons again.
        SendNotifyMessageW(HWND_BROADCAST, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
        MSG message;
        while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
        DestroyWindow(window);
    }

private:
    static void raise(HWND window) {
        if (FindWindowW(L"Shell_TrayWnd", nullptr) != window) SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM w, LPARAM l) {
        if (window != s_window) return DefWindowProcW(window, message, w, l);
        switch (message) {
        case WM_TIMER: raise(window); return 0;
        case WM_CLOSE: PostQuitMessage(0); return 0;
        case WM_COPYDATA: {
            const auto* copy = reinterpret_cast<COPYDATASTRUCT*>(l);
            if (copy->dwData == 1 && copy->cbData >= offsetof(TrayMessage, state)) {
                TrayMessage note{};
                memcpy(&note, copy->lpData, qMin<size_t>(copy->cbData, sizeof note));
                take(note);
            }
            return forward(message, w, l);
        }
        case WM_ACTIVATEAPP:
        case WM_COMMAND: return forward(message, w, l);
        default:
            // Its own messages, such as the one that opens the start menu.
            return message >= WM_USER ? forward(message, w, l) : DefWindowProcW(window, message, w, l);
        }
    }

    static LRESULT forward(UINT message, WPARAM w, LPARAM l) {
        const HWND real = Explorer::taskbar();
        if (!real) return message == WM_COPYDATA;
        if (message != WM_COPYDATA) {
            PostMessageW(real, message, w, l);
            return 0;
        }
        DWORD_PTR result = 0;
        SendMessageTimeoutW(real, message, w, l, SMTO_ABORTIFHUNG, 4000, &result);
        return LRESULT(result);
    }

    static void take(const TrayMessage& note) {
        SystemTrayItem::Data data;
        data.window = reinterpret_cast<HWND>(static_cast<LONG_PTR>(static_cast<LONG>(note.window)));
        data.uid = note.uid;
        if (note.flags & NIF_GUID) data.guid = note.guid;
        if (note.flags & NIF_MESSAGE) data.message = note.callback;
        if (note.flags & NIF_TIP) data.tip = QString::fromWCharArray(note.tip, int(wcsnlen(note.tip, 128)));
        // Only valid until this returns.
        if (note.flags & NIF_ICON) data.image = iconImage(reinterpret_cast<HICON>(static_cast<LONG_PTR>(static_cast<LONG>(note.icon))));
        const bool hiding = (note.flags & NIF_STATE) && (note.stateMask & NIS_HIDDEN);
        data.hidden = hiding && (note.state & NIS_HIDDEN);
        data.version = note.version;
        queue(SystemTray::instance(), [message = note.message, flags = note.flags, data, hiding] { SystemTray::instance()->take(message, flags, data, hiding); });
    }

public:
    static inline HWND s_window = nullptr;
};

SystemTray::SystemTray() {
    QThread* thread = QThread::create(&TrayHost::run);
    const auto start = [thread] {
        if (!thread->isRunning() && !thread->isFinished()) thread->start();
    };
    // The first icons come in before the constructor is through.
    if (Native::instance()->hasTaskbar()) QMetaObject::invokeMethod(this, start, Qt::QueuedConnection);
    // An Explorer that is just starting should not take this window for its own taskbar.
    connect(Native::instance(), &Native::taskbarCreated, this, start, Qt::QueuedConnection);
    QTimer::singleShot(30000, this, start);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [thread] {
        PostMessageW(TrayHost::s_window, WM_CLOSE, 0, 0);
        thread->wait(1000);
    });
    connect(&m_sweep, &QTimer::timeout, this, &SystemTray::sweep);
    m_sweep.start(3000);
}

void SystemTray::take(DWORD message, UINT flags, const SystemTrayItem::Data& data, bool hiding) {
    const QString id = data.guid == GUID{} ? QStringLiteral("%1-%2").arg(quintptr(data.window)).arg(data.uid) : QUuid(data.guid).toString(QUuid::WithoutBraces);
    SystemTrayItem* item = m_known.value(id);
    if (message == NIM_DELETE) {
        if (!item) return;
        m_known.remove(id);
        m_model.remove(item);
        TrayImageProvider::images.remove(id);
        item->deleteLater();
        return;
    }
    if (message != NIM_ADD && message != NIM_MODIFY && message != NIM_SETVERSION) return;
    if (!item) {
        if (message == NIM_SETVERSION) return;
        item = new SystemTrayItem(id, this);
        m_known.insert(id, item);
    }
    SystemTrayItem::Data next = item->data();
    if (data.window) next.window = data.window;
    next.uid = data.uid;
    next.guid = data.guid;
    if (message == NIM_SETVERSION) next.version = data.version;
    if (flags & NIF_MESSAGE) next.message = data.message;
    if (flags & NIF_TIP) next.tip = data.tip;
    if ((flags & NIF_ICON) && !data.image.isNull()) next.image = data.image;
    if (hiding) next.hidden = data.hidden;
    TrayImageProvider::images.insert(id, next.image);
    item->update(next);
    const bool shown = !next.hidden && !next.image.isNull();
    if (shown && m_model.indexOf(item) < 0) m_model.append(item);
    if (!shown) m_model.remove(item);
}

/// Programs that crashed never take their icon away.
void SystemTray::sweep() {
    for (const auto& [id, item] : QHash(m_known).asKeyValueRange()) {
        if (IsWindow(item->data().window)) continue;
        m_known.remove(id);
        m_model.remove(item);
        TrayImageProvider::images.remove(id);
        item->deleteLater();
    }
}

QString SystemTrayItem::icon() const {
    // Explorer has several that aren't about itself.
    if (const QString program = path(); !program.endsWith(u"explorer.exe", Qt::CaseInsensitive))
        if (const QString own = pictures::find({program}); !own.isEmpty()) return iconUrl(own);
    // The address has to change for Image to load it again.
    return QStringLiteral("image://tray/%1/%2").arg(m_id).arg(m_revision);
}

void SystemTrayItem::update(const Data& data) {
    if (data.image != m_data.image) m_revision++;
    m_data = data;
    Q_EMIT changed();
}

void SystemTrayItem::send(UINT event) {
    POINT at;
    GetCursorPos(&at);
    // From version 4 on it's told where, before that which icon.
    if (m_data.version >= NOTIFYICON_VERSION_4) SendNotifyMessageW(m_data.window, m_data.message, MAKEWPARAM(at.x, at.y), MAKELPARAM(event, m_data.uid));
    else SendNotifyMessageW(m_data.window, m_data.message, m_data.uid, event);
}

void SystemTrayItem::activate() {
    AllowSetForegroundWindow(processOf(m_data.window));
    send(WM_LBUTTONDOWN);
    send(WM_LBUTTONUP);
    if (m_data.version >= NOTIFYICON_VERSION) send(NIN_SELECT);
}

void SystemTrayItem::secondaryActivate() {
    AllowSetForegroundWindow(processOf(m_data.window));
    send(WM_MBUTTONDOWN);
    send(WM_MBUTTONUP);
}

void SystemTrayItem::openMenu() {
    // A menu only closes with a click outside when its program is in front.
    INPUT nothing{.type = INPUT_MOUSE};
    SendInput(1, &nothing, sizeof(INPUT));
    AllowSetForegroundWindow(processOf(m_data.window));
    send(WM_RBUTTONDOWN);
    send(WM_RBUTTONUP);
    if (m_data.version >= NOTIFYICON_VERSION) send(WM_CONTEXTMENU);
}
