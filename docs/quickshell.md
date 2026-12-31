# Coming from Quickshell

Types that mean the same have the same name, the same properties and the same signals. A configuration can keep its imports, these all exist:

`Quickshell`, `Quickshell.Io`, `Quickshell.Widgets`, `Quickshell.Wayland`, `Quickshell.Bluetooth`, `Quickshell.Services.SystemTray`, `Quickshell.Services.Mpris`, `Quickshell.Services.Pipewire`, `Quickshell.Services.UPower`, `Quickshell.Services.Notifications`

`import qs.some.folder` works, and so do `//@ pragma Env NAME=value`, `QS_NO_RELOAD_POPUP` and the `Qt5Compat.GraphicalEffects` of Qt.

With `import Winshell` everything comes in one module, and the services have the names of what they are here.

| Quickshell | Winshell |
| --- | --- |
| `Quickshell` | `Winshell` |
| `Mpris`, `MprisPlayer` | `Media`, `MediaPlayer` |
| `Pipewire`, `PwNode` | `Audio`, `AudioNode` |
| `UPower`, `PowerProfiles` | `Power` |
| `NotificationServer` | `Notifications` |
| `Hyprland.workspaces`, `I3.workspaces` | `Workspaces.model` |
| `HyprlandFocusGrab` | `FocusGrab` |
| `WlrLayershell.layer`, `WlrLayershell.keyboardFocus` | `layer` and `keyboardFocus` of `PanelWindow` |
| `~/.config/quickshell` | `~\.config\winshell` |
| `qs ipc call` | `winshell ipc call` |

## Not here

- `Quickshell.Hyprland`, `Quickshell.I3` and what they send to the compositor. Windows are moved through `Toplevel`, desktops through `Workspaces`.
- `WlSessionLock`, `Pam`, `Greetd`. Windows doesn't let programs replace its lock screen. `Session.lock()` locks.
- `QsMenuOpener`. Programs on Windows draw the menu of their tray icon themselves, `SystemTrayItem.openMenu()` asks them to.
- `Process` runs programs of Windows. Scripts for `bash`, `grep` or `nmcli` need another way, or WSL.

## Different

- `GlobalShortcut` takes the keys itself: `keys: "Super+Space"`.
- `NotificationServer` can't be the only one. Windows keeps its notification centre, winshell reads along.
- `Process.signal()` ends the program, whichever signal it is.
- `Socket` and `SocketServer` use named pipes.
- `FileView` reads and writes right away, `blockLoading` and the like do nothing.
- Icon names from a theme mean nothing here. `Winshell.iconPath()` takes a file, a program or an app id.
