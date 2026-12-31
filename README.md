<img src="src/qml/winshell.svg" width="72" alt="">

# winshell

Write your own desktop for Windows in QML. Bars, launchers, sidebars, settings windows, overlays, widgets on the wallpaper, a tiling window manager: they are files of yours, and they load again when you save.

It works like [Quickshell](https://quickshell.org) does on Linux and uses the same names for the same things. The code is its own. Nothing is set up for you, there is no default look.

```qml
import QtQuick
import Winshell

PanelWindow {
    anchors { top: true; left: true; right: true }
    implicitHeight: 32
    color: "#1b1b1f"

    Text {
        anchors.centerIn: parent
        text: Qt.formatDateTime(clock.date, "HH:mm")
        color: "white"
    }
    SystemClock { id: clock; precision: SystemClock.Minutes }
}
```

That is a whole bar. Other windows stay out of its way, and so does the bar when a game is in fullscreen.

## Start

[Build it](#build) and run `winshell`. A small window with links to the docs opens and stays until there is a `~\.config\winshell\shell.qml`. Write one, the bar above will do, and it starts by itself. From then on every save shows up at once.

The [guide](docs/guide.md) goes through it all, [types](docs/types.md) lists everything there is. If you have a Quickshell configuration, [read this](docs/quickshell.md).

## What a shell can use

| | |
| --- | --- |
| Windows of its own | Panels on any edge and layer, popups, ordinary windows. Blur, acrylic, mica. Clicks can go through parts of them. |
| Other windows | List, move, resize, close, put on another desktop, take their title bar away or colour it, live pictures |
| Virtual desktops | Switch, add, remove, rename |
| Explorer | Hide the taskbar and the desktop icons. Tray icons with their menus. |
| Look of Windows | Dark mode, accent colour, wallpaper per monitor, night light. Icons of folders, drives, shortcuts, file types and the recycle bin, mouse pointers. |
| Look of the shell | Fonts and icons out of a folder, nothing to install. Colours out of a picture. |
| Sound and media | Volume of devices and programs, default device, what is playing with cover and position, a spectrum of it |
| Hardware | Brightness, battery, power profile, processor, graphics, memory, network traffic |
| Connections | Wi-Fi networks, Bluetooth devices |
| Notifications | Read and dismiss them, send some of its own, do not disturb |
| Screen | Screenshots, the colour of a pixel, text recognition |
| Keys | Shortcuts that work everywhere, also ones Windows has taken. Send keys to other programs. |
| Everything else | Start programs and read what they print, files, JSON, registry, named pipes, HTTP through QML |

## Commands

```
winshell                       run ~\.config\winshell\shell.qml
winshell -c work               run ~\.config\winshell\work\shell.qml
winshell -p some\file.qml      run any file
winshell -d                    leave the terminal
winshell log -f                what it prints
winshell reload
winshell kill
winshell ipc call search toggle
winshell autostart on
```

`winshell help` has the rest. A shell can offer functions of its own to `ipc call`.

## Build

You need Visual Studio 2022 or later with C++, and Qt 6.8 or later for MSVC 64-bit. In the installer of Qt also tick "Qt 5 Compatibility Module" and "Qt Shader Tools" under Additional Libraries, shells written for Quickshell often use them.

```
pwsh scripts\build.ps1
```

`dist` then has everything in it and runs on a PC without Qt. The script looks for Qt in `C:\Qt`. Somewhere else: `-Qt D:\Qt\6.11.3\msvc2022_64`. With `-Test` it runs the tests as well.

## Limits

- Windows 11, 64-bit. Tested on build 26200. Moving windows between desktops and renaming desktops uses interfaces Microsoft doesn't document, `Workspaces.complete` tells whether they are known for the version that runs.
- The lock screen, the sign-in screen and Ctrl+Alt+Del stay as they are. So does the inside of other programs.
- Windows still draws its own volume overlay and its own notification popups. Do not disturb turns the popups off.
- Windows of programs that run as administrator can't be moved, unless winshell does too.
- Notifications need permission once, in Settings, Privacy & security, Notifications. The names of Wi-Fi networks need the location permission.

## Licence

[MIT](LICENSE). Qt is used under the LGPL.
