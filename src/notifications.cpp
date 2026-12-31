#include "notifications.h"

#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Notifications.Management.h>
#include <winrt/Windows.UI.Notifications.h>
#include <wrl/client.h>

#include "apps.h"

using Microsoft::WRL::ComPtr;
namespace toasts = winrt::Windows::UI::Notifications;
using toasts::Management::UserNotificationListener;
using toasts::Management::UserNotificationListenerAccessStatus;

/// Behind the bell in the notification centre. Without a header.
struct __declspec(uuid("6BFF4732-81EC-4FFB-AE67-B6C1BC29631F")) IQuietHoursSettings : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_UserSelectedProfile(LPWSTR* id) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_UserSelectedProfile(LPCWSTR id) = 0;
};
static constexpr CLSID QuietHoursSettings{0xF53321FA, 0x34F8, 0x4B7F, {0xB9, 0xA3, 0x36, 0x18, 0x77, 0xCB, 0x94, 0xCF}};
/// Notifications of the shell count from here, far from those of Windows.
static constexpr quint32 OWN = 1'000'000'000;
static const wchar_t* const QUIET = L"Microsoft.QuietHoursProfile.PriorityOnly";
static const wchar_t* const LOUD = L"Microsoft.QuietHoursProfile.Unrestricted";

static ComPtr<IQuietHoursSettings> quietHours() {
    ComPtr<IQuietHoursSettings> settings;
    CoCreateInstance(QuietHoursSettings, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&settings));
    return settings;
}

static QString text(const winrt::hstring& from) {
    return QString::fromWCharArray(from.c_str(), qsizetype(from.size()));
}

QString Notification::appIcon() const {
    return m_data.own ? m_data.icon : iconUrl(m_data.appId);
}

void Notification::activate() {
    if (const DesktopEntry* entry = DesktopEntries::instance()->heuristicLookup(m_data.appId)) entry->execute();
    dismiss();
}

void Notification::dismiss() {
    Notifications::instance()->drop(m_data.id);
}

Notifications::Notifications() {
    m_work.setMaxThreadCount(1);
    m_work.setExpiryTimeout(-1);
    // Windows only has an event for apps from the store.
    connect(&m_timer, &QTimer::timeout, this, [this] {
        if (std::exchange(m_busy, true)) return;
        m_work.start([this] {
            needCom();
            QList<Notification::Data> now;
            bool allowed = false, quiet = false;
            try {
                static const auto listener = UserNotificationListener::Current();
                static bool asked = false;
                if (!std::exchange(asked, true)) listener.RequestAccessAsync().get();
                allowed = listener.GetAccessStatus() == UserNotificationListenerAccessStatus::Allowed;
                if (allowed) {
                    for (const toasts::UserNotification& n : listener.GetNotificationsAsync(toasts::NotificationKinds::Toast).get()) {
                        Notification::Data data{.id = n.Id(), .time = QDateTime::fromSecsSinceEpoch(winrt::clock::to_time_t(n.CreationTime()))};
                        // Some programs aren't registered well enough for this to work.
                        try {
                            if (const auto app = n.AppInfo()) {
                                data.appId = text(app.AppUserModelId());
                                if (const auto about = app.DisplayInfo()) data.appName = text(about.DisplayName());
                            }
                        } catch (const winrt::hresult_error&) {
                        }
                        // One that was just dismissed is empty.
                        const auto toast = n.Notification();
                        const auto visual = toast ? toast.Visual() : nullptr;
                        if (const auto binding = visual ? visual.GetBinding(toasts::KnownNotificationBindings::ToastGeneric()) : nullptr) {
                            QStringList lines;
                            for (const auto& line : binding.GetTextElements()) lines.append(text(line.Text()));
                            data.summary = lines.isEmpty() ? QString() : lines.takeFirst();
                            data.body = lines.join(u'\n');
                        }
                        now.append(data);
                    }
                }
            } catch (const winrt::hresult_error& error) {
                static bool said = false;
                if (!std::exchange(said, true)) qWarning().noquote() << "Notifications:" << text(error.message());
            }
            LPWSTR profile = nullptr;
            if (const auto settings = quietHours(); settings && SUCCEEDED(settings->get_UserSelectedProfile(&profile))) {
                quiet = wcscmp(profile, LOUD) != 0;
                CoTaskMemFree(profile);
            }
            queue(this, [this, now, allowed, quiet]() mutable {
                m_busy = false;
                if (quiet != m_quiet) {
                    m_quiet = quiet;
                    Q_EMIT doNotDisturbChanged();
                }
                if (allowed != m_allowed) {
                    m_allowed = allowed;
                    Q_EMIT allowedChanged();
                }
                for (QObject* o : m_model.values())
                    if (const auto* n = static_cast<Notification*>(o); n->data().own) now.append(n->data());
                if (allowed) take(now);
            });
        });
    });
    m_timer.start(700);
}

void Notifications::take(const QList<Notification::Data>& now) {
    const QList<QObject*> old = m_model.values();
    QList<QObject*> next;
    QList<Notification*> fresh;
    for (const Notification::Data& data : now) {
        Notification* one = nullptr;
        for (QObject* o : old)
            if (static_cast<Notification*>(o)->id() == int(data.id)) one = static_cast<Notification*>(o);
        if (!one) fresh.append(one = new Notification(data, this));
        next.append(one);
    }
    std::sort(next.begin(), next.end(), [](QObject* a, QObject* b) { return static_cast<Notification*>(a)->time() > static_cast<Notification*>(b)->time(); });
    m_model.sync(next);
    for (QObject* o : old) {
        if (next.contains(o)) continue;
        Q_EMIT static_cast<Notification*>(o)->closed();
        // A popup may still fade away with it.
        QTimer::singleShot(2000, o, &QObject::deleteLater);
    }
    // Those from before the shell are no news.
    if (!std::exchange(m_first, false))
        for (Notification* one : std::as_const(fresh)) Q_EMIT notification(one);
}

void Notifications::drop(quint32 id) {
    if (id < OWN) m_work.start([id] {
        needCom();
        try {
            UserNotificationListener::Current().RemoveNotification(id);
        } catch (const winrt::hresult_error&) {
            // Gone already
        }
    });
    QList<Notification::Data> rest;
    for (QObject* o : m_model.values())
        if (auto* n = static_cast<Notification*>(o); n->data().id != id) rest.append(n->data());
    take(rest);
}

Notification* Notifications::send(const QString& summary, const QString& body, const QVariantMap& options) {
    static quint32 next = OWN;
    const auto text = [&](const char* name) { return options.value(QLatin1StringView(name)).toString(); };
    auto* one = new Notification({.id = next++, .appId = text("appName"), .appName = text("appName"), .summary = summary, .body = body, .time = QDateTime::currentDateTime(), .own = true, .icon = text("icon"), .image = text("image"), .urgency = options.value("urgency", 1).toInt(), .timeout = options.value("timeout", -1).toInt(), .hints = options.value("hints").toMap()}, this);
    m_model.insert(0, one);
    Q_EMIT notification(one);
    return one;
}

void Notifications::clear() {
    for (QObject* o : m_model.values()) static_cast<Notification*>(o)->dismiss();
}

void Notifications::setDoNotDisturb(bool on) {
    m_work.start([on] {
        needCom();
        const auto settings = quietHours();
        if (!settings || FAILED(settings->put_UserSelectedProfile(on ? QUIET : LOUD))) qWarning() << "This version of Windows does not let programs switch do not disturb";
    });
    if (on == m_quiet) return;
    m_quiet = on;
    Q_EMIT doNotDisturbChanged();
}
