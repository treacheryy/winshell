#include "workspaces.h"

#include <hstring.h>
#include <inspectable.h>
#include <objectarray.h>
#include <servprov.h>
#include <shobjidl.h>
#include <winstring.h>
#include <wrl/client.h>

#include "file.h"
#include "keys.h"
#include "toplevels.h"

using Microsoft::WRL::ComPtr;

// Windows has no public way to switch desktops. These are the interfaces its own shell uses from 24H2 on, as described by
// https://github.com/MScholtes/VirtualDesktop. Their ids change with their layout, so on any other version the
// query for them fails and the keyboard shortcuts of Windows are used.
struct __declspec(uuid("372E1D3B-38D3-42E4-A15B-8AB2B178F513")) IApplicationView : IInspectable {};

struct __declspec(uuid("1841C6D7-4F9D-42C0-AF41-8747538F10E5")) IApplicationViewCollection : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetViews(IObjectArray**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetViewsByZOrder(IObjectArray**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetViewsByAppUserModelId(LPCWSTR, IObjectArray**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetViewForHwnd(HWND, IApplicationView**) = 0;
};

struct __declspec(uuid("3F07F4BE-B107-441A-AF0F-39D82529072C")) IVirtualDesktop : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE IsViewVisible(IApplicationView*, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetId(GUID*) = 0;
};

struct __declspec(uuid("53F5CA0B-158F-4124-900C-057158060B27")) IVirtualDesktopManagerInternal : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetCount(int*) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveViewToDesktop(IApplicationView*, IVirtualDesktop*) = 0;
    virtual HRESULT STDMETHODCALLTYPE CanViewMoveDesktops(IApplicationView*, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentDesktop(IVirtualDesktop**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDesktops(IObjectArray**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAdjacentDesktop(IVirtualDesktop*, int, IVirtualDesktop**) = 0;
    virtual HRESULT STDMETHODCALLTYPE SwitchDesktop(IVirtualDesktop*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SwitchDesktopAndMoveForegroundView(IVirtualDesktop*) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateDesktop(IVirtualDesktop**) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveDesktop(IVirtualDesktop*, int) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveDesktop(IVirtualDesktop*, IVirtualDesktop*) = 0;
    virtual HRESULT STDMETHODCALLTYPE FindDesktop(const GUID*, IVirtualDesktop**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDesktopSwitchIncludeExcludeViews(IVirtualDesktop*, IObjectArray**, IObjectArray**) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDesktopName(IVirtualDesktop*, HSTRING) = 0;
};

static constexpr CLSID ImmersiveShell{0xC2F03A33, 0x21F5, 0x47FA, {0xB4, 0xBB, 0x15, 0x63, 0x62, 0xA2, 0xF2, 0x39}};
static constexpr GUID ManagerInternal{0xC5E0CDCA, 0x7B6E, 0x41B2, {0x9F, 0xC4, 0xD9, 0x39, 0x75, 0xCC, 0x46, 0x7B}};

struct DesktopCom {
    ComPtr<IVirtualDesktopManager> manager;
    ComPtr<IVirtualDesktopManagerInternal> internal;
    ComPtr<IApplicationViewCollection> views;

    void connect() {
        manager.Reset();
        internal.Reset();
        views.Reset();
        CoCreateInstance(CLSID_VirtualDesktopManager, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&manager));
        ComPtr<IServiceProvider> shell;
        if (FAILED(CoCreateInstance(ImmersiveShell, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&shell)))) return;
        shell->QueryService(ManagerInternal, IID_PPV_ARGS(&internal));
        shell->QueryService(__uuidof(IApplicationViewCollection), IID_PPV_ARGS(&views));
    }
    ComPtr<IVirtualDesktop> find(const QUuid& id) {
        ComPtr<IVirtualDesktop> desktop;
        const GUID guid = id;
        // Explorer may have started again since the last time.
        if (internal && HRESULT_FACILITY(internal->FindDesktop(&guid, &desktop)) == FACILITY_WIN32 && !desktop) {
            connect();
            if (internal) internal->FindDesktop(&guid, &desktop);
        }
        return desktop;
    }
};

static const QString KEY = QStringLiteral("HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\VirtualDesktops");

void Workspace::update(int index, const QString& name, bool active) {
    if (index == m_index && name == m_name && active == m_active) return;
    m_index = index;
    m_name = name;
    m_active = active;
    Q_EMIT changed();
}

void Workspace::activate() {
    Workspaces::instance()->activate(this);
}

void Workspace::remove() {
    Workspaces::instance()->remove(this);
}

void Workspace::setName(const QString& name) {
    Workspaces::instance()->rename(this, name);
}

Workspaces::Workspaces() : m_com(std::make_shared<DesktopCom>()) {
    m_com->connect();
    m_event = CreateEventW(nullptr, false, false, nullptr);
    auto* notifier = new QWinEventNotifier(m_event, this);
    connect(notifier, &QWinEventNotifier::activated, this, [this] {
        arm();
        read();
        ToplevelManager::instance()->refreshWorkspaces();
    });
    RegOpenKeyExW(HKEY_CURRENT_USER, KEY.section(u'\\', 1).toStdWString().c_str(), 0, KEY_NOTIFY, &m_key);
    // It wasn't there yet, or started again.
    connect(Native::instance(), &Native::taskbarCreated, this, [this] {
        m_com->connect();
        read();
        ToplevelManager::instance()->refreshWorkspaces();
    }, Qt::QueuedConnection);
    arm();
    read();
}

void Workspaces::arm() {
    if (m_key) RegNotifyChangeKeyValue(m_key, true, REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_CHANGE_NAME, m_event, true);
}

void Workspaces::read() {
    const QByteArray ids = registry::read(KEY, QStringLiteral("VirtualDesktopIDs")).toByteArray();
    const QByteArray now = registry::read(KEY, QStringLiteral("CurrentVirtualDesktop")).toByteArray();
    const auto uuid = [](const QByteArray& data, qsizetype at) {
        GUID guid{};
        if (data.size() >= at + qsizetype(sizeof guid)) memcpy(&guid, data.constData() + at, sizeof guid);
        return QUuid(guid);
    };
    QList<QObject*> next;
    Workspace* active = nullptr;
    // There is one desktop even when Windows has never written them down.
    const qsizetype count = qMax<qsizetype>(1, ids.size() / qsizetype(sizeof(GUID)));
    for (qsizetype i = 0; i < count; i++) {
        const QUuid id = uuid(ids, i * qsizetype(sizeof(GUID)));
        Workspace* workspace = nullptr;
        for (QObject* o : m_model.values())
            if (static_cast<Workspace*>(o)->uuid() == id) workspace = static_cast<Workspace*>(o);
        if (!workspace) workspace = new Workspace(id, this);
        const bool current = count == 1 || id == uuid(now, 0);
        workspace->update(int(i) + 1, registry::read(KEY + QStringLiteral("\\Desktops\\") + id.toString().toUpper(), QStringLiteral("Name")).toString(), current);
        if (current) active = workspace;
        next.append(workspace);
    }
    const QList<QObject*> old = m_model.values();
    m_model.sync(next);
    for (QObject* o : old)
        if (!next.contains(o)) QTimer::singleShot(2000, o, &QObject::deleteLater);
    if (active == m_active) return;
    m_active = active;
    Q_EMIT activeChanged();
}

bool Workspaces::isComplete() {
    return m_com->internal && m_com->views;
}

Workspace* Workspaces::of(HWND window) const {
    GUID id{};
    if (!m_com->manager || FAILED(m_com->manager->GetWindowDesktopId(window, &id)) || QUuid(id).isNull()) return nullptr;
    for (QObject* o : m_model.values())
        if (static_cast<Workspace*>(o)->uuid() == QUuid(id)) return static_cast<Workspace*>(o);
    return nullptr;
}

bool Workspaces::isCurrent(HWND window) const {
    BOOL current = true;
    if (m_com->manager) m_com->manager->IsWindowOnCurrentVirtualDesktop(window, &current);
    return current;
}

void Workspaces::activate(Workspace* workspace) {
    if (!workspace || workspace == m_active) return;
    if (const auto desktop = m_com->find(workspace->uuid()); desktop && SUCCEEDED(m_com->internal->SwitchDesktop(desktop.Get()))) return;
    const int by = workspace->index() - (m_active ? m_active->index() : 1);
    QStringList keys;
    for (int i = 0; i < qAbs(by); i++) keys.append(by > 0 ? QStringLiteral("Ctrl+Super+Right") : QStringLiteral("Ctrl+Super+Left"));
    pressKeys(keys.join(u' '));
}

void Workspaces::step(int by) {
    if (m_active) activate(static_cast<Workspace*>(m_model.get(m_active->index() - 1 + by)));
}

void Workspaces::create() {
    ComPtr<IVirtualDesktop> made;
    if (!m_com->internal || FAILED(m_com->internal->CreateDesktop(&made))) pressKeys(QStringLiteral("Ctrl+Super+D"));
}

void Workspaces::remove(Workspace* workspace) {
    const int at = m_model.indexOf(workspace);
    auto* neighbour = static_cast<Workspace*>(m_model.get(at ? at - 1 : 1));
    if (at < 0 || !neighbour) return;
    const auto desktop = m_com->find(workspace->uuid()), other = m_com->find(neighbour->uuid());
    if (desktop && other) m_com->internal->RemoveDesktop(desktop.Get(), other.Get());
    else if (workspace == m_active) pressKeys(QStringLiteral("Ctrl+Super+F4"));
}

void Workspaces::rename(Workspace* workspace, const QString& name) {
    const auto desktop = m_com->find(workspace->uuid());
    HSTRING text = nullptr;
    if (!desktop || FAILED(WindowsCreateString(reinterpret_cast<LPCWSTR>(name.utf16()), UINT32(name.size()), &text))) return;
    m_com->internal->SetDesktopName(desktop.Get(), text);
    WindowsDeleteString(text);
}

void Workspaces::move(HWND window, Workspace* workspace) {
    const auto desktop = m_com->find(workspace->uuid());
    ComPtr<IApplicationView> view;
    if (!desktop || !m_com->views || FAILED(m_com->views->GetViewForHwnd(window, &view)) || FAILED(m_com->internal->MoveViewToDesktop(view.Get(), desktop.Get())))
        return void(qWarning() << "Windows did not let the window move to another desktop");
    if (Toplevel* toplevel = ToplevelManager::instance()->find(window)) toplevel->setWorkspace(workspace);
}
