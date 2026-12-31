# Guide

A shell is a folder with a `shell.qml` in it. winshell loads the file, and everything that is in there exists while it runs. QML itself is explained in the [documentation of Qt](https://doc.qt.io/qt-6/qmlreference.html), this page is about what winshell adds.

There is none at first:

```
mkdir ~\.config\winshell
notepad ~\.config\winshell\shell.qml
winshell
```

Save the file and the shell loads it again. If it has an error the old one keeps running and the error shows up on the screen, in the terminal and in `winshell log`.

## Panels

A `PanelWindow` sticks to the edges it is anchored to. Two opposite edges stretch it.

```qml
import QtQuick
import Winshell

ShellRoot {
    PanelWindow {
        anchors { left: true; top: true; bottom: true }
        margins { left: 8; top: 8; bottom: 8 }
        implicitWidth: 48
        color: "#202024"
    }
}
```

It takes its space from the other windows. `exclusionMode: ExclusionMode.Ignore` makes it float over them, and `exclusiveZone: 30` takes 30 pixels whatever its size.

`layer` says what it is over. `Layer.Top` is the default and goes under fullscreen windows, `Layer.Overlay` goes over them. `Layer.Bottom` and `Layer.Background` are under every window, on the desktop.

One for each monitor:

```qml
Variants {
    model: Winshell.screens

    PanelWindow {
        required property ShellScreen modelData
        screen: modelData
        // ...
    }
}
```

`Variants` keeps up when monitors come and go.

### Shape and glass

With `color: "transparent"` only what you draw shows. The clicks still land on the whole window, `mask` says which part takes them:

```qml
PanelWindow {
    color: "transparent"
    mask: Region { item: pill }
    Rectangle { id: pill; radius: 16; /* ... */ }
}
```

An empty `Region {}` lets all of them through.

`backdrop: Backdrop.Acrylic` blurs what is behind the window, with `backdropColor` over it. Windows blurs the whole rectangle, so give it round corners with `corners: Corners.Round`.

### Motion

`motion: PanelMotion.Slide` brings a panel in from its edge and takes it out the same way. `Pop` and `Fade` are for those that belong to no edge. A panel in a `Loader` has to stay loaded until its `backingWindowVisible` is false.

### Keyboard

A panel doesn't take the keyboard unless you say so. `keyboardFocus: KeyboardFocus.Exclusive` takes it when the panel opens and hands it back to the window before when it closes, which is right for a launcher. `OnDemand` waits for a click.

```qml
PanelWindow {
    id: launcher
    visible: false
    keyboardFocus: KeyboardFocus.Exclusive
    exclusionMode: ExclusionMode.Ignore
    implicitWidth: 500
    implicitHeight: 50

    TextInput {
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: launcher.visible = false
        Keys.onReturnPressed: {
            DesktopEntries.heuristicLookup(text)?.execute()
            launcher.visible = false
        }
    }
    GlobalShortcut { keys: "Super+Space"; onPressed: launcher.visible = !launcher.visible }
    FocusGrab { active: launcher.visible; windows: [launcher]; onCleared: launcher.visible = false }
}
```

`FocusGrab` tells when someone clicks elsewhere. `GlobalShortcut` works in every program and wins over Windows, so `Super+E` or `Super` alone can be yours too. Only `Ctrl+Alt+Del` and `Super+L` can't.

## Popups and ordinary windows

A `PopupWindow` hangs from an item of another window and stays on the screen.

```qml
PopupWindow {
    anchor.item: button
    anchor.edges: Edges.Bottom
    anchor.gravity: Edges.Bottom
    grabFocus: true
    visible: button.open
    onClosed: button.open = false
}
```

`FloatingWindow` is a window like that of any program, for settings and the like. `titleBar: false` draws your content up to the top edge and keeps the three buttons, `buttons: false` leaves them out too, `backdrop: Backdrop.Mica` gives it the look of the Settings app.

A window that is rarely open belongs in a `LazyLoader`, which makes it when `active` turns true. With `source` in place of the component its files aren't read before that either, and `loading: true` reads them in the background. That way the bar is there first when you sign in.

## Windows of other programs

`ToplevelManager.toplevels` is a model for views. `values` of it is a list for scripts.

```qml
Repeater {
    model: ToplevelManager.toplevels

    IconImage {
        required property Toplevel modelData
        source: modelData.icon
        opacity: modelData.minimized ? 0.5 : 1
        TapHandler { onTapped: modelData.activate() }
    }
}
```

A `Toplevel` can be moved with `geometry`, minimized, closed, made transparent, put on another desktop, or lose its title bar with `decorated: false`. `ScreencopyView { captureSource: toplevel; live: true }` shows a live picture of it. [tiling.qml](../examples/tiling.qml) is a window manager made of this.

## Files and settings

`FileView` reads and writes a file. With a `JsonAdapter` the properties are the file:

```qml
FileView {
    path: Winshell.shellPath("settings.json")
    watchChanges: true
    onFileChanged: reload()
    onAdapterUpdated: writeAdapter()

    JsonAdapter {
        id: settings
        property int height: 32
        property string colour: "#1b1b1f"
        property JsonObject clock: JsonObject {
            property bool seconds: false
        }
    }
}
```

`settings.height = 40` writes the file, and editing the file changes `settings.height`.

What should survive a reload but not a restart goes into `PersistentProperties`. For things you want to share between files make a singleton, a file such as `Theme.qml` that starts with `pragma Singleton` and has a `Singleton` in it. Every file next to it can then use `Theme.something`.

## Programs

```qml
Process {
    command: ["git", "-C", "C:/work", "status", "--short"]
    running: true
    stdout: StdioCollector {
        onStreamFinished: console.log(text)
    }
}
```

`SplitParser` in place of `StdioCollector` gives you one line at a time, for programs that keep running. PowerShell reaches what winshell has no type for: `["pwsh", "-NoProfile", "-Command", "..."]`. It takes a moment to start, so keep one running and write to it with `stdinEnabled: true` if you need it often.

To start something and forget it: `Winshell.execDetached(["notepad"])`, or `Winshell.open("https://example.org")` for anything Explorer could open.

## Folders, fonts and icons

Files next to each other see each other. Larger shells use folders, and every folder is a module: `import qs.modules.bar` brings in the files of `modules/bar`, wherever the import is written.

Fonts in a folder called `fonts` work by their name and need no installing. A symbol that the font of a text doesn't have is looked for in them as well. They stay open while the shell runs, so end it before you overwrite one.

A picture in a folder called `icons` takes the place of the icon of a program, in everything that shows icons. Name it after the program or its app id:

```
icons\firefox.svg
icons\code.png
icons\Microsoft.WindowsTerminal.ico
```

`winshell log` shows the names of the fonts as they are loaded. A change in either folder loads the shell again.

Lines at the top of `shell.qml` set environment variables before Qt starts:

```qml
//@ pragma Env QT_SCALE_FACTOR=1.25
```

## Changing Windows

```qml
Binding { target: Explorer; property: "taskbarVisible"; value: false }
```

The taskbar is gone and comes back when the shell ends, also when it crashes. In the same way `WindowsTheme.dark = true` switches to dark mode and `WindowsTheme.setWallpaper(path, screen)` changes the wallpaper. These two stay after the shell ends.

Windows' own icons and mouse pointers:

```qml
WindowsIcons.set("recycle bin", Winshell.shellPath("icons/bin.svg"))
WindowsIcons.set(".txt", Winshell.shellPath("icons/text.svg"))
WindowsIcons.set("D:/Games", Winshell.shellPath("icons/games.ico"))
WindowsIcons.set("cursor arrow", Winshell.shellPath("arrow.svg"))
```

They take ico, cur, ani, svg and png. `WindowsIcons.reset("recycle bin")` brings back what was there before, `resetAll()` does it for all of them. `WindowsIcons.names` lists what goes by a name.

The accent colour is `WindowsTheme.accentColor`. Title bars and borders are set for each window:

```qml
Instantiator {
    model: ToplevelManager.toplevels
    delegate: QtObject {
        required property Toplevel modelData
        Component.onCompleted: {
            modelData.titleBarColor = "#1b1b1f"
            modelData.borderColor = "#5b5bf6"
        }
    }
}
```

`ScreenFilter.temperature = 4500` makes all screens warmer until the shell ends.

What else Windows keeps in the registry you can bind to:

```qml
RegistryValue {
    id: extensions
    key: "HKCU/Software/Microsoft/Windows/CurrentVersion/Explorer/Advanced"
    name: "HideFileExt"
}
Switch { checked: extensions.value === 0; onToggled: extensions.value = checked ? 0 : 1 }
```

## From outside

```qml
IpcHandler {
    target: "bar"
    property bool shown: true
    function toggle(): void { shown = !shown }
    function say(text: string): string { return "You said " + text }
}
```

```
winshell ipc call bar toggle
winshell ipc call bar say hello
winshell ipc get bar shown
winshell ipc show
```

Arguments arrive as text and turn into the types the function names. That way anything that can start a program can control the shell: AutoHotkey, a Stream Deck, the task scheduler.

## Editor

Editors with the QML language server, such as VS Code with the Qt extension, complete and check the types of winshell with a `.qmlls.ini` next to your `shell.qml`. The paths are those of the folder `qml` next to `winshell.exe`:

```
[General]
no-cmake-calls=true
buildDir="C:/winshell/qml"
importPaths="C:/winshell/qml"
```

## When something is off

- `winshell log -f` shows errors and what `console.log()` prints.
- `QML_IMPORT_TRACE=1` in the environment tells why an import fails.
- Nothing on the screen but no error: a `PanelWindow` without anchors is 100 by 100 pixels in the middle of the screen, and white.
