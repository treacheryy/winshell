#include "system.h"

#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <magnification.h>
#include <netioapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wincred.h>
#include <wrl/client.h>

#include "file.h"

using Microsoft::WRL::ComPtr;

// SystemStats

/// Opening the counters of Windows takes a quarter of a second, so another thread does all of it.
struct SystemStats::Gpu {
    HANDLE query = nullptr, counter = nullptr;
    std::atomic<bool> busy = false;
    std::atomic<qreal> load = 0;

    ~Gpu() {
        if (query) PdhCloseQuery(query);
    }
    void measure() {
        if (!query && !PdhOpenQueryW(nullptr, 0, &query)) PdhAddEnglishCounterW(query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &counter);
        DWORD size = 0, count = 0;
        if (!counter || PdhCollectQueryData(query) || PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &size, &count, nullptr) != PDH_MORE_DATA) return;
        std::vector<char> buffer(size);
        auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
        if (PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &size, &count, items)) return;
        // One for each program and engine. Those of an engine add up.
        QHash<QString, double> engines;
        for (DWORD i = 0; i < count; i++) engines[QString::fromWCharArray(items[i].szName).section(QStringLiteral("_luid"), 1)] += items[i].FmtValue.doubleValue;
        double most = 0;
        for (const double one : std::as_const(engines)) most = qMax(most, one);
        load = qBound(0.0, most / 100, 1.0);
    }
};

SystemStats::SystemStats(QObject* parent) : QObject(parent), m_load(std::make_shared<Gpu>()) {
    m_timer.setInterval(2000);
    connect(&m_timer, &QTimer::timeout, this, &SystemStats::measure);
    measure();
    m_timer.start();
}

void SystemStats::setInterval(int interval) {
    if (interval == m_timer.interval()) return;
    m_timer.setInterval(qMax(100, interval));
    Q_EMIT intervalChanged();
}

void SystemStats::setRunning(bool running) {
    if (running == m_timer.isActive()) return;
    if (running) {
        measure();
        m_timer.start();
    } else {
        m_timer.stop();
    }
    Q_EMIT runningChanged();
}

static quint64 number(const FILETIME& time) {
    return quint64(time.dwHighDateTime) << 32 | time.dwLowDateTime;
}

void SystemStats::measure() {
    const qreal seconds = m_since.isValid() ? m_since.restart() / 1000.0 : (m_since.start(), 0.0);

    // The time of the kernel has the idle time in it.
    FILETIME idle, kernel, user;
    GetSystemTimes(&idle, &kernel, &user);
    const quint64 busy = number(kernel) + number(user);
    if (m_busy && busy > m_busy) m_cpu = qBound(0.0, 1 - qreal(number(idle) - m_idle) / (busy - m_busy), 1.0);
    m_idle = number(idle);
    m_busy = busy;

    MEMORYSTATUSEX memory{.dwLength = sizeof memory};
    GlobalMemoryStatusEx(&memory);
    m_memoryTotal = qreal(memory.ullTotalPhys);
    m_memoryUsed = qreal(memory.ullTotalPhys - memory.ullAvailPhys);
    // What Windows calls the page file has the memory in it.
    m_swapTotal = qreal(memory.ullTotalPageFile - memory.ullTotalPhys);
    m_swapUsed = qBound(0.0, qreal(memory.ullTotalPageFile - memory.ullAvailPageFile) - m_memoryUsed, m_swapTotal);

    MIB_IF_TABLE2* table = nullptr;
    if (!GetIfTable2(&table)) {
        quint64 in = 0, out = 0;
        for (ULONG i = 0; i < table->NumEntries; i++) {
            const MIB_IF_ROW2& row = table->Table[i];
            if (!row.InterfaceAndOperStatusFlags.HardwareInterface || row.InterfaceAndOperStatusFlags.FilterInterface || row.OperStatus != IfOperStatusUp) continue;
            in += row.InOctets;
            out += row.OutOctets;
        }
        FreeMibTable(table);
        m_down = seconds > 0 && in >= m_in && m_in ? (in - m_in) / seconds : 0;
        m_up = seconds > 0 && out >= m_out && m_out ? (out - m_out) / seconds : 0;
        m_in = in;
        m_out = out;
    }

    // What the last round found, this one ends later.
    m_gpu = m_load->load;
    if (!m_load->busy.exchange(true))
        QThreadPool::globalInstance()->start([load = m_load] {
            load->measure();
            load->busy = false;
        });
    m_uptime = GetTickCount64() / 1000.0;
    Q_EMIT updated();
}

// WindowsTheme

static const QString PERSONALIZE = QStringLiteral("HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize");

WindowsTheme::WindowsTheme() {
    read();
    // Windows says it several times in a row.
    auto* later = new QTimer(this);
    later->setSingleShot(true);
    later->setInterval(100);
    connect(later, &QTimer::timeout, this, &WindowsTheme::read);
    connect(Native::instance(), &Native::settingChanged, later, qOverload<>(&QTimer::start));
    // Explorer is the one that knows the wallpaper.
    connect(Native::instance(), &Native::taskbarCreated, later, qOverload<>(&QTimer::start));
    // It says nothing about a wallpaper set through IDesktopWallpaper.
    auto* picture = new RegistryValue(this);
    picture->setKey(QStringLiteral("HKCU\\Control Panel\\Desktop"));
    picture->setName(QStringLiteral("WallPaper"));
    picture->componentComplete();
    connect(picture, &RegistryValue::valueChanged, later, qOverload<>(&QTimer::start));
}

static ComPtr<IDesktopWallpaper> wallpapers() {
    ComPtr<IDesktopWallpaper> one;
    CoCreateInstance(CLSID_DesktopWallpaper, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&one));
    return one;
}

/// Windows names monitors by device here.
static std::wstring deviceOf(IDesktopWallpaper* all, const ShellScreen* screen) {
    UINT count = 0;
    all->GetMonitorDevicePathCount(&count);
    for (UINT i = 0; screen && i < count; i++) {
        LPWSTR id = nullptr;
        RECT rect{};
        if (FAILED(all->GetMonitorDevicePathAt(i, &id))) continue;
        const std::wstring device = id;
        CoTaskMemFree(id);
        const RECT full = screen->info().rcMonitor;
        if (SUCCEEDED(all->GetMonitorRECT(device.c_str(), &rect)) && EqualRect(&rect, &full)) return device;
    }
    return {};
}

QString WindowsTheme::wallpaperOf(ShellScreen* screen) const {
    const auto all = wallpapers();
    if (!all) return {};
    LPWSTR path = nullptr;
    const std::wstring device = deviceOf(all.Get(), screen);
    if (FAILED(all->GetWallpaper(device.empty() ? nullptr : device.c_str(), &path)) || !path) return {};
    const QString result = QString::fromWCharArray(path);
    CoTaskMemFree(path);
    // Programs such as Wallpaper Engine leave this empty.
    return result.isEmpty() ? registry::read(QStringLiteral("HKCU\\Control Panel\\Desktop"), QStringLiteral("WallPaper")).toString() : result;
}

void WindowsTheme::read() {
    const bool dark = registry::read(PERSONALIZE, QStringLiteral("AppsUseLightTheme")).toInt() == 0;
    // Written as 0xAABBGGRR.
    const quint32 accent = registry::read(QStringLiteral("HKCU\\Software\\Microsoft\\Windows\\DWM"), QStringLiteral("AccentColor")).toUInt();
    const QColor color(int(accent & 255), int(accent >> 8 & 255), int(accent >> 16 & 255));
    const QString wallpaper = wallpaperOf(Screens::instance()->primary());
    if (dark == m_dark && color == m_accent && wallpaper == m_wallpaper) return;
    m_dark = dark;
    m_accent = color;
    m_wallpaper = wallpaper;
    Q_EMIT changed();
}

void WindowsTheme::setDark(bool dark) {
    if (dark == m_dark) return;
    for (const char* name : {"AppsUseLightTheme", "SystemUsesLightTheme"}) registry::write(PERSONALIZE, QString::fromLatin1(name), dark ? 0 : 1);
    QThreadPool::globalInstance()->start([] {
        SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, LPARAM(L"ImmersiveColorSet"), SMTO_ABORTIFHUNG, 200, nullptr);
    });
    read();
}

void WindowsTheme::setAccentColor(const QColor& color) {
    if (color == m_accent) return;
    // What the Settings app calls. It has a number in place of a name.
    struct Preference {
        DWORD start, accent;
    };
    static const auto set = reinterpret_cast<HRESULT(WINAPI*)(const Preference*, BOOL)>(GetProcAddress(LoadLibraryW(L"uxtheme"), MAKEINTRESOURCEA(122)));
    const DWORD value = 0xFF000000 | RGB(color.red(), color.green(), color.blue());
    const Preference preference{value, value};
    if (!set || FAILED(set(&preference, true))) return void(qWarning() << "Could not set the accent colour");
    // Or Windows takes it out of the next wallpaper.
    registry::write(QStringLiteral("HKCU\\Control Panel\\Desktop"), QStringLiteral("AutoColorization"), 0);
    read();
}

void WindowsTheme::setWallpaper(const QString& given, ShellScreen* screen) {
    const QString path = QDir::toNativeSeparators(given.startsWith(u"file:") ? QUrl(given).toLocalFile() : given);
    const auto all = wallpapers();
    const std::wstring device = all ? deviceOf(all.Get(), screen) : std::wstring();
    const HRESULT result = all ? all->SetWallpaper(device.empty() ? nullptr : device.c_str(), path.toStdWString().c_str()) : E_FAIL;
    if (FAILED(result)) qWarning().noquote() << "Could not set the wallpaper" << path + u':' << errorText(result);
    read();
}

// Explorer

HWND Explorer::taskbar() {
    // Asked for with every message to the tray. Explorer makes a new one when it restarts.
    static std::atomic<HWND> last = nullptr;
    if (IsWindow(last)) return last;
    HWND window = nullptr;
    while ((window = FindWindowExW(nullptr, window, L"Shell_TrayWnd", nullptr)))
        if (QFileInfo(processPath(processOf(window))).fileName().compare(u"explorer.exe", Qt::CaseInsensitive) == 0) return last = window;
    return nullptr;
}

void Explorer::show(bool visible) {
    QList<HWND> bars{taskbar()};
    HWND window = nullptr;
    while ((window = FindWindowExW(nullptr, window, L"Shell_SecondaryTrayWnd", nullptr))) bars.append(window);
    for (const HWND bar : std::as_const(bars))
        if (bar && bool(IsWindowVisible(bar)) != visible) ShowWindowAsync(bar, visible ? SW_SHOWNA : SW_HIDE);
}

static void setBarState(int state) {
    APPBARDATA data{.cbSize = sizeof data, .hWnd = Explorer::taskbar(), .lParam = state};
    if (data.hWnd) SHAppBarMessage(ABM_SETSTATE, &data);
}

Explorer::Explorer() {
    // Explorer brings its taskbar back for all sorts of reasons.
    m_again.setInterval(400);
    connect(&m_again, &QTimer::timeout, this, [] { show(false); });
    connect(Native::instance(), &Native::taskbarCreated, this, [this] {
        if (!m_taskbar) hide();
    });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { setTaskbarVisible(true); });
}

void Explorer::setTaskbarVisible(bool visible) {
    if (visible == m_taskbar) return;
    m_taskbar = visible;
    if (visible) {
        m_again.stop();
        if (m_state >= 0) setBarState(std::exchange(m_state, -1));
        show(true);
    } else {
        hide();
        m_again.start();
    }
    Q_EMIT taskbarVisibleChanged();
}

void Explorer::hide() {
    if (!Native::instance()->hasTaskbar()) return;
    APPBARDATA data{.cbSize = sizeof data};
    // After a crash of Explorer it's already the one set here.
    if (m_state < 0) m_state = int(SHAppBarMessage(ABM_GETSTATE, &data));
    if (!m_guarded) m_guarded = QProcess::startDetached(QCoreApplication::applicationDirPath() + QStringLiteral("/winshellw.exe"), {QStringLiteral("--guard"), QString::number(GetCurrentProcessId()), QString::number(m_state)});
    if (!m_guarded) qWarning() << "The taskbar would not come back after a crash, winshellw.exe is missing";
    // Hidden by itself it gives its space back.
    setBarState(ABS_AUTOHIDE);
    show(false);
}

int Explorer::guard(DWORD pid, int state) {
    if (HANDLE process = OpenProcess(SYNCHRONIZE, false, pid)) {
        WaitForSingleObject(process, INFINITE);
        CloseHandle(process);
    }
    setBarState(state);
    show(true);
    return 0;
}

/// The list with the icons, in Progman or in a WorkerW.
static HWND iconView() {
    HWND view = FindWindowExW(FindWindowW(L"Progman", nullptr), nullptr, L"SHELLDLL_DefView", nullptr);
    for (HWND worker = nullptr; !view && (worker = FindWindowExW(nullptr, worker, L"WorkerW", nullptr));) view = FindWindowExW(worker, nullptr, L"SHELLDLL_DefView", nullptr);
    return view;
}

bool Explorer::desktopIconsVisible() const {
    SHELLSTATEW state{};
    SHGetSetSettings(&state, SSF_HIDEICONS, false);
    return !state.fHideIcons;
}

void Explorer::setDesktopIconsVisible(bool visible) {
    if (visible == desktopIconsVisible()) return;
    // What the menu of the desktop sends.
    SendMessageTimeoutW(iconView(), WM_COMMAND, 0x7402, 0, SMTO_ABORTIFHUNG, 500, nullptr);
    Q_EMIT desktopIconsVisibleChanged();
}

// ScreenFilter

ScreenFilter::ScreenFilter() {
    // Windows also does this by itself when the program is killed.
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        if (std::exchange(m_open, false)) MagUninitialize();
    });
}

/// By Tanner Helland, from measurements of black bodies.
std::array<float, 3> ScreenFilter::tint(int kelvin) {
    if (kelvin >= 6500) return {1, 1, 1};
    const double t = qMax(1000, kelvin) / 100.0;
    const double green = (99.4708025861 * std::log(t) - 161.1195681661) / 255, blue = t <= 19 ? 0 : (138.5177312231 * std::log(t - 10) - 305.0447927307) / 255;
    return {1, float(qBound(0.0, green, 1.0)), float(qBound(0.0, blue, 1.0))};
}

void ScreenFilter::setTemperature(int kelvin) {
    kelvin = qBound(1000, kelvin, 6500);
    if (kelvin == m_temperature) return;
    m_temperature = kelvin;
    apply();
}

void ScreenFilter::setBrightness(qreal brightness) {
    // Black screens would leave no way back.
    brightness = qBound(0.1, brightness, 1.0);
    if (qFuzzyCompare(brightness, m_brightness)) return;
    m_brightness = brightness;
    apply();
}

void ScreenFilter::apply() {
    const bool plain = m_temperature >= 6500 && m_brightness >= 1;
    if (plain) {
        if (std::exchange(m_open, false)) MagUninitialize();
    } else if (m_open || (m_open = MagInitialize())) {
        const auto left = tint(m_temperature);
        MAGCOLOREFFECT effect{};
        for (int i = 0; i < 3; i++) effect.transform[i][i] = left[size_t(i)] * float(m_brightness);
        effect.transform[3][3] = effect.transform[4][4] = 1;
        if (!MagSetFullscreenColorEffect(&effect)) qWarning().noquote() << "ScreenFilter:" << qt_error_string(int(GetLastError()));
    }
    Q_EMIT changed();
}

// Secrets

Secrets::Secrets() = default;

static std::wstring credential(const QString& name) {
    return (QStringLiteral("winshell/") + name).toStdWString();
}

QString Secrets::get(const QString& name) const {
    PCREDENTIALW found = nullptr;
    if (!CredReadW(credential(name).c_str(), CRED_TYPE_GENERIC, 0, &found)) return {};
    const QString text = QString::fromUtf8(reinterpret_cast<const char*>(found->CredentialBlob), found->CredentialBlobSize);
    CredFree(found);
    return text;
}

bool Secrets::set(const QString& name, const QString& text) const {
    std::wstring target = credential(name), user = L"winshell";
    if (text.isEmpty()) return CredDeleteW(target.c_str(), CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND;
    QByteArray bytes = text.toUtf8();
    CREDENTIALW entry{.Type = CRED_TYPE_GENERIC, .TargetName = target.data(), .CredentialBlobSize = DWORD(bytes.size()), .CredentialBlob = reinterpret_cast<LPBYTE>(bytes.data()), .Persist = CRED_PERSIST_LOCAL_MACHINE, .UserName = user.data()};
    if (CredWriteW(&entry, 0)) return true;
    qWarning().noquote() << "Secrets:" << qt_error_string(int(GetLastError()));
    return false;
}
