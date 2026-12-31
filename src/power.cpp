#include "power.h"

#include <powrprof.h>
#include <sddl.h>

#include "file.h"

// The power mode in the settings of Windows is an overlay over the balanced plan. powrprof.dll has the functions, no header does.
static constexpr GUID SAVER{0x961CC777, 0x2547, 0x4F9D, {0x81, 0x74, 0x7D, 0x86, 0x18, 0x1B, 0x8A, 0x7A}};
static constexpr GUID FAST{0xDED574B5, 0x45A0, 0x4F42, {0x87, 0x37, 0x46, 0x34, 0x5C, 0x09, 0xC2, 0x38}};

template <class F>
static F overlay(const char* name) {
    return reinterpret_cast<F>(GetProcAddress(GetModuleHandleW(L"powrprof.dll"), name));
}

Power::Power() {
    m_timer.setInterval(15000);
    connect(&m_timer, &QTimer::timeout, this, &Power::read);
    connect(Native::instance(), &Native::powerChanged, this, &Power::read);
    read();
    // The profile can change on PCs without a battery as well, and Windows doesn't tell.
    m_timer.start();
}

void Power::read() {
    SYSTEM_POWER_STATUS status{};
    GetSystemPowerStatus(&status);
    SYSTEM_BATTERY_STATE battery{};
    CallNtPowerInformation(SystemBatteryState, nullptr, 0, &battery, sizeof battery);
    Now now;
    now.present = !(status.BatteryFlag & 128) && status.BatteryFlag != 255;
    now.onBattery = status.ACLineStatus == 0;
    if (now.present) {
        now.percentage = status.BatteryLifePercent <= 100 ? status.BatteryLifePercent / 100.0 : 0;
        now.state = status.BatteryFlag & 8 ? Charging : now.onBattery ? Discharging : now.percentage >= 0.99 ? FullyCharged : PendingCharge;
        const auto rate = LONG(battery.Rate);
        now.rate = rate == LONG(0x80000000) ? 0 : qAbs(rate) / 1000.0;
        if (now.state == Discharging && status.BatteryLifeTime != DWORD(-1)) now.toEmpty = status.BatteryLifeTime;
        if (now.state == Charging && rate > 0 && battery.MaxCapacity > battery.RemainingCapacity) now.toFull = 3600.0 * (battery.MaxCapacity - battery.RemainingCapacity) / rate;
    }
    if (now != m_now) {
        m_now = now;
        Q_EMIT changed();
    }
    // Another process answers this, not always at once.
    QThreadPool::globalInstance()->start([this] {
        GUID mode{};
        static const auto get = overlay<DWORD(WINAPI*)(GUID*)>("PowerGetEffectiveOverlayScheme");
        if (get) get(&mode);
        queue(this, [this, profile = mode == SAVER ? PowerProfile::PowerSaver : mode == FAST ? PowerProfile::Performance : PowerProfile::Balanced] {
            if (profile == m_profile) return;
            m_profile = profile;
            Q_EMIT profileChanged();
        });
    });
}

void Power::setProfile(PowerProfile::Enum profile) {
    static const auto set = overlay<DWORD(WINAPI*)(GUID)>("PowerSetActiveOverlayScheme");
    if (!set || set(profile == PowerProfile::PowerSaver ? SAVER : profile == PowerProfile::Performance ? FAST : GUID{})) return void(qWarning() << "Windows did not change the power mode");
    read();
}

// Session

Session::Session() {
    connect(Native::instance(), &Native::lockedChanged, this, [this](bool locked) {
        m_locked = locked;
        Q_EMIT lockedChanged();
    });
}

static bool allowed() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) return false;
    TOKEN_PRIVILEGES rights{.PrivilegeCount = 1, .Privileges = {{.Attributes = SE_PRIVILEGE_ENABLED}}};
    LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &rights.Privileges[0].Luid);
    AdjustTokenPrivileges(token, false, &rights, 0, nullptr, nullptr);
    CloseHandle(token);
    return true;
}

static void leave(UINT how) {
    allowed();
    if (!ExitWindowsEx(how, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_FLAG_PLANNED)) qWarning().noquote() << "Windows did not do it:" << errorText(HRESULT_FROM_WIN32(GetLastError()));
}

QString Session::picture() const {
    HANDLE token;
    alignas(TOKEN_USER) BYTE user[256];
    DWORD size;
    QString id;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        wchar_t* text;
        if (GetTokenInformation(token, TokenUser, user, sizeof user, &size) && ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(user)->User.Sid, &text)) {
            id = QString::fromWCharArray(text);
            LocalFree(text);
        }
        CloseHandle(token);
    }
    const QString own = registry::read(QStringLiteral("HKLM/SOFTWARE/Microsoft/Windows/CurrentVersion/AccountPicture/Users/") + id, QStringLiteral("Image448")).toString();
    return QDir::fromNativeSeparators(QFile::exists(own) ? own : qEnvironmentVariable("ProgramData") + QStringLiteral("/Microsoft/User Account Pictures/user-192.png"));
}

void Session::lock() {
    LockWorkStation();
}

void Session::logout() {
    leave(EWX_LOGOFF);
}

void Session::reboot() {
    leave(EWX_REBOOT);
}

void Session::shutdown() {
    leave(EWX_POWEROFF | EWX_HYBRID_SHUTDOWN);
}

static void sleep(bool deep) {
    allowed();
    // Only returns once the PC is awake again.
    QThreadPool::globalInstance()->start([deep] { SetSuspendState(deep, false, false); });
}

void Session::suspend() {
    sleep(false);
}

void Session::hibernate() {
    sleep(true);
}

void Session::turnOffScreens() {
    PostMessageW(Native::instance()->window(), WM_SYSCOMMAND, SC_MONITORPOWER, 2);
}

// IdleMonitor

void IdleMonitor::componentComplete() {
    connect(&m_timer, &QTimer::timeout, this, &IdleMonitor::check);
    connect(this, &IdleMonitor::settingsChanged, this, &IdleMonitor::check);
    check();
}

void IdleMonitor::check() {
    LASTINPUTINFO last{.cbSize = sizeof last};
    GetLastInputInfo(&last);
    const qreal since = (GetTickCount() - last.dwTime) / 1000.0;
    bool idle = m_enabled && since >= m_timeout;
    if (idle && m_respect && !m_idle) {
        ULONG kept = 0;
        CallNtPowerInformation(SystemExecutionState, nullptr, 0, &kept, sizeof kept);
        idle = !(kept & ES_DISPLAY_REQUIRED);
    }
    if (m_enabled) m_timer.start(idle ? 200 : qMax(500, int((m_timeout - since) * 1000)));
    else m_timer.stop();
    if (idle == m_idle) return;
    m_idle = idle;
    Q_EMIT isIdleChanged();
}

// IdleInhibitor

void IdleInhibitor::setEnabled(bool enabled) {
    static int count = 0;
    if (enabled == m_enabled) return;
    m_enabled = enabled;
    count += enabled ? 1 : -1;
    SetThreadExecutionState(count ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : ES_CONTINUOUS);
    Q_EMIT enabledChanged();
}
