#include "compat.h"

#include "apps.h"
#include "audio.h"
#include "bluetooth.h"
#include "capture.h"
#include "colors.h"
#include "file.h"
#include "io.h"
#include "ipc.h"
#include "media.h"
#include "power.h"
#include "shell.h"
#include "toplevels.h"
#include "tray.h"

LayershellAttached::LayershellAttached(PanelWindow* panel) : QObject(panel), m_panel(panel) {
    connect(panel, &PanelWindow::layerChanged, this, &LayershellAttached::changed);
    connect(panel, &PanelWindow::keyboardFocusChanged, this, &LayershellAttached::changed);
    connect(panel, &PanelWindow::placementChanged, this, &LayershellAttached::changed);
}

LayershellAttached* Layershell::qmlAttachedProperties(QObject* object) {
    auto* panel = qobject_cast<PanelWindow*>(object);
    if (!panel) qmlWarning(object) << "WlrLayershell only goes on a PanelWindow";
    return panel ? new LayershellAttached(panel) : nullptr;
}

MenuAnchor::MenuAnchor(QObject* parent) : QObject(parent), m_anchor(new PopupAnchor(this)) {}

void MenuAnchor::open() {
    if (auto* item = qobject_cast<SystemTrayItem*>(m_menu)) item->openMenu();
}

template <class T>
static void singleton(const char* module, const char* name) {
    qmlRegisterSingletonType<T>(module, 1, 0, name, [](QQmlEngine* engine, QJSEngine* js) -> QObject* { return T::create(engine, js); });
}

template <class T>
static void given(const char* module, const char* name) {
    qmlRegisterUncreatableType<T>(module, 1, 0, name, QStringLiteral("Only comes from winshell"));
}

static void names(const QMetaObject& type, const char* module, const char* name) {
    qmlRegisterUncreatableMetaObject(type, module, 1, 0, name, QStringLiteral("Only has names in it"));
}

static void file(const char* module, const char* name) {
    qmlRegisterType(QUrl(QStringLiteral("qrc:/qt/qml/Winshell/%1.qml").arg(QLatin1StringView(name))), module, 1, 0, name);
}

void registerQuickshell() {
    static bool done = false;
    if (std::exchange(done, true)) return;

    const char* module = "Quickshell";
    singleton<Global>(module, "Quickshell");
    singleton<DesktopEntries>(module, "DesktopEntries");
    qmlRegisterType<Scope>(module, 1, 0, "Scope");
    qmlRegisterType<ShellRoot>(module, 1, 0, "ShellRoot");
    qmlRegisterType<Singleton>(module, 1, 0, "Singleton");
    qmlRegisterType<Variants>(module, 1, 0, "Variants");
    qmlRegisterType<LazyLoader>(module, 1, 0, "LazyLoader");
    qmlRegisterType<PersistentProperties>(module, 1, 0, "PersistentProperties");
    qmlRegisterType<SystemClock>(module, 1, 0, "SystemClock");
    qmlRegisterType<Region>(module, 1, 0, "Region");
    qmlRegisterType<ScriptModel>(module, 1, 0, "ScriptModel");
    qmlRegisterType<PanelWindow>(module, 1, 0, "PanelWindow");
    qmlRegisterType<FloatingWindow>(module, 1, 0, "FloatingWindow");
    qmlRegisterType<PopupWindow>(module, 1, 0, "PopupWindow");
    qmlRegisterType<ColorQuantizer>(module, 1, 0, "ColorQuantizer");
    qmlRegisterType<MenuAnchor>(module, 1, 0, "QsMenuAnchor");
    given<ShellWindow>(module, "QsWindow");
    given<ShellScreen>(module, "ShellScreen");
    given<ObjectModel>(module, "ObjectModel");
    given<DesktopEntry>(module, "DesktopEntry");
    given<PopupAnchor>(module, "PopupAnchor");
    names(ExclusionMode::staticMetaObject, module, "ExclusionMode");
    names(PanelMotion::staticMetaObject, module, "PanelMotion");
    names(PopupAdjustment::staticMetaObject, module, "PopupAdjustment");
    names(edges::staticMetaObject, module, "Edges");

    module = "Quickshell.Io";
    qmlRegisterType<Process>(module, 1, 0, "Process");
    qmlRegisterType<SplitParser>(module, 1, 0, "SplitParser");
    qmlRegisterType<StdioCollector>(module, 1, 0, "StdioCollector");
    qmlRegisterType<Socket>(module, 1, 0, "Socket");
    qmlRegisterType<SocketServer>(module, 1, 0, "SocketServer");
    qmlRegisterType<FileView>(module, 1, 0, "FileView");
    names(FileViewError::staticMetaObject, module, "FileViewError");
    qmlRegisterType<JsonAdapter>(module, 1, 0, "JsonAdapter");
    qmlRegisterType<JsonObject>(module, 1, 0, "JsonObject");
    qmlRegisterType<IpcHandler>(module, 1, 0, "IpcHandler");

    module = "Quickshell.Widgets";
    for (const char* name : {"IconImage", "ClippingRectangle", "WrapperItem", "WrapperRectangle", "WrapperMouseArea"}) file(module, name);

    module = "Quickshell.Wayland";
    qmlRegisterType<Layershell>(module, 1, 0, "WlrLayershell");
    names(Layer::staticMetaObject, module, "WlrLayer");
    names(KeyboardFocus::staticMetaObject, module, "WlrKeyboardFocus");
    singleton<ToplevelManager>(module, "ToplevelManager");
    given<Toplevel>(module, "Toplevel");
    qmlRegisterType<ScreencopyView>(module, 1, 0, "ScreencopyView");
    qmlRegisterType<IdleMonitor>(module, 1, 0, "IdleMonitor");
    qmlRegisterType<IdleInhibitor>(module, 1, 0, "IdleInhibitor");

    module = "Quickshell.Services.SystemTray";
    singleton<SystemTray>(module, "SystemTray");
    given<SystemTrayItem>(module, "SystemTrayItem");
    names(TrayStatus::staticMetaObject, module, "Status");

    module = "Quickshell.Services.Mpris";
    singleton<Media>(module, "Mpris");
    given<MediaPlayer>(module, "MprisPlayer");
    names(MediaPlayer::staticMetaObject, module, "MprisPlaybackState");
    names(MediaPlayer::staticMetaObject, module, "MprisLoopState");

    module = "Quickshell.Services.Pipewire";
    singleton<Audio>(module, "Pipewire");
    given<AudioNode>(module, "PwNode");
    given<AudioNode>(module, "PwNodeAudio");
    qmlRegisterType<ObjectTracker>(module, 1, 0, "PwObjectTracker");

    module = "Quickshell.Services.UPower";
    singleton<Power>(module, "UPower");
    singleton<Power>(module, "PowerProfiles");
    names(Power::staticMetaObject, module, "UPowerDeviceState");
    names(PowerProfile::staticMetaObject, module, "PowerProfile");

    module = "Quickshell.Services.Notifications";
    qmlRegisterType<NotificationServer>(module, 1, 0, "NotificationServer");
    given<Notification>(module, "Notification");
    names(NotificationUrgency::staticMetaObject, module, "NotificationUrgency");

    module = "Quickshell.Bluetooth";
    singleton<Bluetooth>(module, "Bluetooth");
    given<BluetoothDevice>(module, "BluetoothDevice");
}
