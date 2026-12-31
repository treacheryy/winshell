#include "native.h"

#include <dwmapi.h>
#include <wtsapi32.h>

#include "system.h"

QString errorText(HRESULT code) {
    return qt_error_string(HRESULT_FACILITY(code) == FACILITY_WIN32 ? HRESULT_CODE(code) : code);
}

QString className(HWND window) {
    wchar_t name[256];
    return QString::fromWCharArray(name, GetClassNameW(window, name, 256));
}

DWORD processOf(HWND window) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    return pid;
}

QString processPath(DWORD pid) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid);
    if (!process) return {};
    wchar_t path[1024];
    DWORD size = 1024;
    const bool ok = QueryFullProcessImageNameW(process, 0, path, &size);
    CloseHandle(process);
    return ok ? QString::fromWCharArray(path, size) : QString();
}

void takeForeground(HWND window) {
    INPUT nothing{.type = INPUT_MOUSE};
    SendInput(1, &nothing, sizeof(INPUT));
    SetForegroundWindow(window);
}

void setExStyle(HWND window, DWORD add, DWORD remove) {
    const auto old = static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE));
    const DWORD next = (old & ~remove) | add;
    if (next != old) SetWindowLongPtrW(window, GWL_EXSTYLE, next);
}

RECT frameOf(HWND window) {
    RECT rect{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof rect))) GetWindowRect(window, &rect);
    return rect;
}

QImage iconImage(HICON icon) {
    return icon ? QImage::fromHICON(icon) : QImage();
}

void needCom(COINIT mode) {
    thread_local struct Com {
        HRESULT result;
        explicit Com(COINIT mode) : result(CoInitializeEx(nullptr, mode)) {}
        ~Com() {
            if (SUCCEEDED(result)) CoUninitialize();
        }
    } com(mode);
}

static Native* made = nullptr;

Native* Native::instance() {
    if (!made) new Native;
    return made;
}

static UINT taskbarMessage() {
    static const UINT message = RegisterWindowMessageW(L"TaskbarCreated");
    return message;
}

Native::Native() {
    made = this;
    m_taskbar = Explorer::taskbar();
    WNDCLASSW type{};
    type.lpfnWndProc = proc;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = L"WinshellNative";
    RegisterClassW(&type);
    m_window = CreateWindowExW(WS_EX_TOOLWINDOW, type.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, type.hInstance, nullptr);
    ChangeWindowMessageFilterEx(m_window, taskbarMessage(), MSGFLT_ALLOW, nullptr);
    WTSRegisterSessionNotification(m_window, NOTIFY_FOR_THIS_SESSION);
}

LRESULT CALLBACK Native::proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (!instance()->m_window) return DefWindowProcW(window, message, w, l);
    switch (message) {
    case WM_SETTINGCHANGE:
        if (w == SPI_SETWORKAREA) Q_EMIT instance()->workAreaChanged();
        Q_EMIT instance()->settingChanged(l ? QString::fromWCharArray(reinterpret_cast<const wchar_t*>(l)) : QString());
        break;
    case WM_DISPLAYCHANGE: Q_EMIT instance()->displaysChanged(); break;
    case WM_POWERBROADCAST: Q_EMIT instance()->powerChanged(); break;
    case WM_WTSSESSION_CHANGE:
        if (w == WTS_SESSION_LOCK || w == WTS_SESSION_UNLOCK) Q_EMIT instance()->lockedChanged(w == WTS_SESSION_LOCK);
        break;
    default:
        // The tray sends this as well, to see the icons of every program. Only a new taskbar means that Explorer started again.
        if (message == taskbarMessage())
            if (HWND bar = Explorer::taskbar(); bar != std::exchange(instance()->m_taskbar, bar)) Q_EMIT instance()->taskbarCreated();
    }
    return DefWindowProcW(window, message, w, l);
}
