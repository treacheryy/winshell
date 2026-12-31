# Types

All of them come with `import Winshell`. Properties can be written unless it says otherwise.

## Shell

### Winshell

The shell itself, its folders, and what fits nowhere else. Singleton.

| Name | Type | |
| --- | --- | --- |
| `screens` | `list<ShellScreen>`, read only |  |
| `processId` | `int`, read only |  |
| `version` | `string`, read only |  |
| `shellDir` | `string`, read only | The folder of shell.qml. `shellRoot` and `configDir` are the same. |
| `shellRoot` | `string`, read only |  |
| `configDir` | `string`, read only |  |
| `dataDir` | `string`, read only | In %LOCALAPPDATA%\\winshell, one for each shell. |
| `stateDir` | `string`, read only |  |
| `cacheDir` | `string`, read only |  |
| `workingDirectory` | `string` |  |
| `watchFiles` | `bool` | Loads the shell again when one of its files changes. |
| `autostart` | `bool` | Starts this shell when you sign in, with a task in the Task Scheduler. |
| `clipboardText` | `string` |  |
| `reload(hard?: bool)` |  | `hard` also forgets what PersistentProperties kept. |
| `quit()` |  |  |
| `env(name: string)` | `var` |  |
| `execDetached(command: var)` |  | A list of program and arguments, or `{ command, workingDirectory, environment }`. It outlives the shell. |
| `open(target: string, arguments?: string, admin?: bool)` |  | Opens a file, folder, program or link the way Explorer does. |
| `start(file: string)` |  | Starts another file as a shell of its own, such as a settings window. |
| `call(target: string, function: string, arguments?: list<string>)` | `string` | Calls a function of an IpcHandler in this shell, as `winshell ipc call` does. |
| `playSound(file: string)` |  | A .wav file. |
| `sendKeys(keys: string)` |  | Presses keys in the window in front, such as "Ctrl+C" or "Super+Tab". |
| `iconPath(name: string, fallback?: var)` | `string` | Address of the icon of a file, a program, or an app id, for Image. |
| `shellPath(path: string)` | `string` |  |
| `configPath(path: string)` | `string` |  |
| `dataPath(path: string)` | `string` |  |
| `statePath(path: string)` | `string` |  |
| `cachePath(path: string)` | `string` |  |
| `screenAt(x: real, y: real)` | `ShellScreen` |  |
| `cursorPosition()` | `point` |  |
| `inhibitReloadPopup()` |  | Keeps the notice after a reload away. Call it in `onReloadCompleted`. |
| `reloadCompleted()` | signal |  |
| `reloadFailed(errorString: string)` | signal |  |

### Scope

Groups objects that aren't items.

### ShellRoot

The outermost object of shell.qml. Has everything of Scope.

### Singleton

Root of a file with `pragma Singleton`. Has everything of Scope.

### Variants

Makes one `delegate` for each value of `model` and gives it the value as `modelData`.

| Name | Type | |
| --- | --- | --- |
| `delegate` | `Component` |  |
| `model` | `var` |  |
| `instances` | `list<QtObject>`, read only |  |

### LazyLoader

Makes its component when it's needed, right away with `active` or in the background with `loading`.

| Name | Type | |
| --- | --- | --- |
| `item` | `QtObject`, read only |  |
| `active` | `bool` |  |
| `activeAsync` | `bool` |  |
| `loading` | `bool` |  |
| `component` | `Component` |  |
| `source` | `url` |  |

### PersistentProperties

Its properties keep their values when the shell is loaded again. Has everything of Scope.

| Name | Type | |
| --- | --- | --- |
| `reloadableId` | `string` |  |
| `loaded()` | signal |  |
| `reloaded()` | signal |  |

### SystemClock

The time, on the second, the minute or the hour.

Precision: `SystemClock.Hours`, `SystemClock.Minutes`, `SystemClock.Seconds`

| Name | Type | |
| --- | --- | --- |
| `enabled` | `bool` |  |
| `precision` | `Precision` |  |
| `date` | `date`, read only |  |
| `hours` | `int`, read only |  |
| `minutes` | `int`, read only |  |
| `seconds` | `int`, read only |  |

### Region

A part of a window, made of an item or a rectangle and the regions inside it.

Shape: `Region.Rect`, `Region.Ellipse`

Intersection: `Region.Combine`, `Region.Subtract`, `Region.Intersect`, `Region.Xor`

| Name | Type | |
| --- | --- | --- |
| `item` | `Item` |  |
| `x` | `real` |  |
| `y` | `real` |  |
| `width` | `real` |  |
| `height` | `real` |  |
| `radius` | `real` |  |
| `shape` | `Shape` |  |
| `intersection` | `Intersection` |  |
| `regions` | `list<Region>`, read only |  |
| `contains(point: point)` | `bool` |  |

### Edges

Sides of a rectangle, for popups.

`Edges.None`, `Edges.Top`, `Edges.Left`, `Edges.Right`, `Edges.Bottom`

### margins

A length for each side.

| Name | Type | |
| --- | --- | --- |
| `left` | `int` |  |
| `right` | `int` |  |
| `top` | `int` |  |
| `bottom` | `int` |  |

### panelAnchors

| Name | Type | |
| --- | --- | --- |
| `left` | `bool` |  |
| `right` | `bool` |  |
| `top` | `bool` |  |
| `bottom` | `bool` |  |

### IpcHandler

Functions of the shell that `winshell ipc call <target> <function>` runs.

| Name | Type | |
| --- | --- | --- |
| `target` | `string` |  |
| `enabled` | `bool` |  |

### GlobalShortcut

A key combination that works in every program. Also ones Windows uses, such as "Super+V", and "Super" alone.

| Name | Type | |
| --- | --- | --- |
| `keys` | `string` |  |
| `enabled` | `bool` |  |
| `isPressed` | `bool`, read only |  |
| `name` | `string` |  |
| `description` | `string` |  |
| `pressed()` | signal |  |
| `released()` | signal |  |

### TypingMonitor

Tells that something is typed, in any program. It doesn't know what.

| Name | Type | |
| --- | --- | --- |
| `enabled` | `bool` |  |
| `typed()` | signal |  |

### Keyboard

The keyboard layouts, and keys pressed for the user. Singleton.

| Name | Type | |
| --- | --- | --- |
| `name` | `string`, read only | Of the window in front, such as "English (United States)". |
| `code` | `string`, read only | Its country, such as "us". |
| `layouts` | `list<var>`, read only | All that are installed, each with `name` and `code`. |
| `press(scanCode: int)` |  | Holds a key down by its scan code. Those with a prefix start with 0xE0, such as 0xE05B. |
| `release(scanCode: int)` |  |  |

## Windows of the shell

### Backdrop

What Windows draws behind a window.

`Backdrop.None`, `Backdrop.Blur`, `Backdrop.Acrylic`, `Backdrop.Mica`, `Backdrop.MicaAlt`

### Corners

Rounding done by Windows.

`Corners.Square`, `Corners.SmallRound`, `Corners.Round`

### QsWindow

What all windows share. Use PanelWindow, FloatingWindow or PopupWindow.

| Name | Type | |
| --- | --- | --- |
| `visible` | `bool` |  |
| `backingWindowVisible` | `bool`, read only |  |
| `implicitWidth` | `int` |  |
| `implicitHeight` | `int` |  |
| `screen` | `ShellScreen` |  |
| `mask` | `Region` | Clicks outside of it reach the window behind. All of the window takes them without one. |
| `backdrop` | `Backdrop` | Drawn by Windows behind the whole window, to be seen through a transparent `color`. |
| `backdropColor` | `color` | Colour over the blur of a Blur or Acrylic backdrop. |
| `corners` | `Corners` | Round corners from Windows, which also cut the backdrop. |
| `itemPosition(item: Item)` | `point` |  |
| `itemRect(item: Item)` | `rect` |  |
| `mapFromItem(item: Item, at: point)` | `point` | From the coordinates of an item to those of its window. |
| `mapFromItem(item: Item, x: real, y: real)` | `point` |  |
| `mapFromItem(item: Item, area: rect)` | `rect` |  |
| `mapFromItem(item: Item, x: real, y: real, width: real, height: real)` | `rect` |  |
| `activate()` |  | Brings it to the front and gives it the keyboard. |
| `closed()` | signal |  |

### ShellWindowAttached

`QsWindow.window` in any item.

| Name | Type | |
| --- | --- | --- |
| `window` | `QtObject`, read only |  |
| `contentItem` | `Item`, read only |  |
| `itemPosition(item: Item)` | `point` |  |
| `itemRect(item: Item)` | `rect` |  |
| `mapFromItem(item: Item, at: point)` | `point` | From the coordinates of an item to those of its window. |
| `mapFromItem(item: Item, x: real, y: real)` | `point` |  |
| `mapFromItem(item: Item, area: rect)` | `rect` |  |
| `mapFromItem(item: Item, x: real, y: real, width: real, height: real)` | `rect` |  |

### FloatingWindow

An ordinary window with a title bar and a place in the taskbar. Has everything of QsWindow.

| Name | Type | |
| --- | --- | --- |
| `minimumSize` | `size` |  |
| `maximumSize` | `size` |  |
| `minimized` | `bool` |  |
| `maximized` | `bool` |  |
| `fullscreen` | `bool` |  |
| `titleBar` | `bool` | false draws the content under the title bar, only the three buttons stay. |
| `buttons` | `bool` | The three of them in the title bar. |

### ExclusionMode

Auto reserves the size of the panel, Normal what `exclusiveZone` says, Ignore nothing and also covers what others reserved.

`ExclusionMode.Normal`, `ExclusionMode.Ignore`, `ExclusionMode.Auto`

### Layer

Background and Bottom are under all windows. Top is over them except for fullscreen ones, Overlay over everything.

`Layer.Background`, `Layer.Bottom`, `Layer.Top`, `Layer.Overlay`

### KeyboardFocus

Exclusive takes the keyboard when the panel opens and gives it back when it closes. OnDemand takes it with a click.

`KeyboardFocus.None`, `KeyboardFocus.OnDemand`, `KeyboardFocus.Exclusive`

### PanelMotion

How a panel comes and goes. Slide moves it in from the edge it sticks to, or from the bottom if there is none.

`PanelMotion.None`, `PanelMotion.Fade`, `PanelMotion.Pop`, `PanelMotion.Slide`

### PanelWindow

A window that sticks to the edges of a screen. Has everything of QsWindow.

| Name | Type | |
| --- | --- | --- |
| `anchors` | `panelAnchors` | Opposite edges stretch it between them. |
| `margins` | `margins` |  |
| `exclusiveZone` | `int` | Pixels other windows stay out of, with ExclusionMode.Normal. |
| `exclusionMode` | `ExclusionMode` |  |
| `layer` | `Layer` |  |
| `aboveWindows` | `bool` |  |
| `keyboardFocus` | `KeyboardFocus` |  |
| `focusable` | `bool` |  |
| `motion` | `PanelMotion` | `backingWindowVisible` stays true until it has moved away. |

### PopupAdjustment

What a popup may do to stay on the screen.

`PopupAdjustment.None`, `PopupAdjustment.SlideX`, `PopupAdjustment.SlideY`, `PopupAdjustment.Slide`, `PopupAdjustment.FlipX`, `PopupAdjustment.FlipY`, `PopupAdjustment.Flip`, `PopupAdjustment.ResizeX`, `PopupAdjustment.ResizeY`, `PopupAdjustment.Resize`, `PopupAdjustment.All`

### PopupAnchor

Part of PopupWindow.

| Name | Type | |
| --- | --- | --- |
| `window` | `QtObject` |  |
| `item` | `Item` | Follows this item, in place of `rect`. |
| `rect` | `rect` |  |
| `margins` | `margins` |  |
| `edges` | `Edges` | The point of the rectangle it hangs from. |
| `gravity` | `Edges` | Where it grows from there. |
| `adjustment` | `int` |  |
| `updateAnchor()` |  |  |

### PopupWindow

A window next to a part of another one, such as a menu or a tooltip. Has everything of QsWindow.

| Name | Type | |
| --- | --- | --- |
| `anchor` | `PopupAnchor`, read only |  |
| `grabFocus` | `bool` | Takes the keyboard, and closes with a click anywhere else. |

### FocusGrab

Tells when the mouse is pressed outside of some windows.

| Name | Type | |
| --- | --- | --- |
| `active` | `bool` |  |
| `windows` | `list<QtObject>` |  |
| `cleared()` | signal |  |

## Screens, windows and desktops

### ShellScreen

A monitor. Positions and sizes are in the pixels QML uses. In Winshell.screens.

| Name | Type | |
| --- | --- | --- |
| `name` | `string`, read only |  |
| `model` | `string`, read only |  |
| `serialNumber` | `string`, read only |  |
| `primary` | `bool`, read only |  |
| `x` | `int`, read only |  |
| `y` | `int`, read only |  |
| `width` | `int`, read only |  |
| `height` | `int`, read only |  |
| `workArea` | `rect`, read only |  |
| `devicePixelRatio` | `real`, read only |  |
| `refreshRate` | `real`, read only |  |
| `fullscreen` | `bool`, read only | A window covers all of it, such as a game. |
| `brightness` | `real` | 0 to 1, or -1 when the monitor can't be asked. |
| `toString()` | `string` |  |

### Toplevel

A window of any program. In ToplevelManager.toplevels.

| Name | Type | |
| --- | --- | --- |
| `appId` | `string`, read only | The app id Windows groups it by, or the name of its program. |
| `path` | `string`, read only |  |
| `processId` | `int`, read only |  |
| `handle` | `int`, read only |  |
| `icon` | `string`, read only |  |
| `title` | `string`, read only |  |
| `activated` | `bool`, read only |  |
| `lastActive` | `real`, read only | Milliseconds since 1970, for the order of Alt+Tab. |
| `minimized` | `bool` |  |
| `maximized` | `bool` |  |
| `fullscreen` | `bool`, read only |  |
| `resizable` | `bool`, read only |  |
| `geometry` | `rect` | In the coordinates of the screens, without the invisible borders. Writing it moves the window. |
| `moving` | `bool`, read only | Someone drags or resizes it right now. |
| `screen` | `ShellScreen`, read only |  |
| `screens` | `list<ShellScreen>`, read only |  |
| `workspace` | `Workspace`, read only |  |
| `alwaysOnTop` | `bool` |  |
| `opacity` | `real` |  |
| `decorated` | `bool` | false takes away the title bar and the border. It comes back when the shell ends. |
| `borderColor` | `color` | Transparent is the colour Windows picks. |
| `titleBarColor` | `color` | Only seen on programs that leave their title bar to Windows. |
| `titleTextColor` | `color` |  |
| `corners` | `Corners` |  |
| `activate()` |  |  |
| `close()` |  | Asks it to close, it may ask back. |
| `kill()` |  | Ends its program. |
| `moveToWorkspace(workspace: Workspace)` |  |  |
| `closed()` | signal |  |

### ToplevelManager

The windows Alt+Tab would show. Singleton.

| Name | Type | |
| --- | --- | --- |
| `toplevels` | `ObjectModel`, read only |  |
| `activeToplevel` | `Toplevel`, read only | Null for the desktop. A panel of the shell with the keyboard leaves it as it is. |
| `overlays` | `list<string>` | Programs that are no work of their own, such as a launcher, by app id, path or file name. The two above leave them out. |
| `overlayToplevels` | `ObjectModel`, read only | The windows of those programs, also ones that Alt+Tab wouldn't show. |

### Workspace

A virtual desktop. In Workspaces.model.

| Name | Type | |
| --- | --- | --- |
| `id` | `string`, read only |  |
| `index` | `int`, read only | Counts from 1. |
| `name` | `string` |  |
| `active` | `bool`, read only |  |
| `activate()` |  |  |
| `remove()` |  | Its windows go to the one next to it. |

### Workspaces

The virtual desktops of Windows. Singleton.

| Name | Type | |
| --- | --- | --- |
| `model` | `ObjectModel`, read only |  |
| `active` | `Workspace`, read only |  |
| `complete` | `bool`, read only | Whether windows can be moved and desktops renamed. Only on versions of Windows this knows. |
| `create()` |  |  |
| `next()` |  |  |
| `previous()` |  |  |

### ScreencopyView

A live picture of a window or a screen.

| Name | Type | |
| --- | --- | --- |
| `captureSource` | `QtObject` | A Toplevel or a ShellScreen. |
| `live` | `bool` | Only one picture while it's off. |
| `paintCursor` | `bool` |  |
| `hasContent` | `bool`, read only | Windows gives none of a minimized window. |
| `sourceSize` | `size`, read only |  |
| `constraintSize` | `size` | The implicit size keeps the shape of the source within this. |
| `captureFrame()` |  | Another picture while `live` is off. |
| `stopped()` | signal |  |

### Snapshot

Still pictures of the screens, and what is on them. Singleton.

| Name | Type | |
| --- | --- | --- |
| `save(screen: ShellScreen, file: string)` | `bool` | Saves a whole screen as a picture. The folder is made if needed. |
| `crop(picture: string, area: rect, file?: string)` | `bool` | Cuts a part out of a picture, in its pixels. Without a file to save to it goes to the clipboard. |
| `paste(file: string)` | `bool` | Saves the picture on the clipboard. False when there's none. |
| `colorAt(x: real, y: real)` | `color` | The colour at a place on the screens. |

### TextReader

Finds text in a picture, in the languages installed in Windows.

| Name | Type | |
| --- | --- | --- |
| `running` | `bool`, read only |  |
| `lines` | `list<var>`, read only | Each with `text`, `x`, `y`, `width` and `height`, in the pixels of the picture. |
| `text` | `string`, read only |  |
| `read(picture: string, area?: rect)` |  | An empty area is the whole picture. |

## Processes and files

### DataStreamParser

Takes what a program or a socket writes. Use SplitParser or StdioCollector.

| Name | Type | |
| --- | --- | --- |
| `read(data: string)` | signal |  |

### SplitParser

`read` for each line, or each part that ends with `splitMarker`. An empty marker passes everything on as it comes. Has everything of DataStreamParser.

| Name | Type | |
| --- | --- | --- |
| `splitMarker` | `string` |  |

### StdioCollector

Everything a program wrote, in one piece. Has everything of DataStreamParser.

| Name | Type | |
| --- | --- | --- |
| `text` | `string`, read only |  |
| `data` | `bytes`, read only |  |
| `waitForEnd` | `bool` | false fills `text` while the program still runs. |
| `streamFinished()` | signal |  |

### Process

A program that ends with the shell.

| Name | Type | |
| --- | --- | --- |
| `command` | `list<string>` |  |
| `running` | `bool` |  |
| `processId` | `var`, read only |  |
| `workingDirectory` | `string` |  |
| `environment` | `var` | Added to the environment. null removes a variable. |
| `clearEnvironment` | `bool` |  |
| `stdout` | `DataStreamParser` |  |
| `stderr` | `DataStreamParser` |  |
| `stdinEnabled` | `bool` |  |
| `exec(command: var)` |  | Stops what runs and starts this. |
| `write(data: string)` |  |  |
| `startDetached()` |  |  |
| `signal(int)` |  | Windows has no signals, any of them ends the program. |
| `started()` | signal |  |
| `exited(exitCode: int, exitStatus: int)` | signal |  |

### Socket

A named pipe.

| Name | Type | |
| --- | --- | --- |
| `path` | `string` |  |
| `connected` | `bool` |  |
| `parser` | `DataStreamParser` |  |
| `write(data: string)` |  |  |
| `flush()` |  |  |
| `error(error: int)` | signal |  |

### SocketServer

Listens on a named pipe and makes a `handler` for each connection.

| Name | Type | |
| --- | --- | --- |
| `path` | `string` |  |
| `active` | `bool` |  |
| `handler` | `Component` |  |

### JsonObject

Properties of it, or of a type made from it, are an object in the file.

### JsonAdapter

The file of a FileView as properties. Has everything of JsonObject.

| Name | Type | |
| --- | --- | --- |
| `changed()` | signal |  |

### FileViewError

Why a FileView failed.

`FileViewError.Success`, `FileViewError.Unknown`, `FileViewError.FileNotFound`

### FileView

Reads and writes a file.

| Name | Type | |
| --- | --- | --- |
| `path` | `string` |  |
| `loaded` | `bool`, read only |  |
| `watchChanges` | `bool` | Emits `fileChanged` when another program writes to it. Call reload() to take it in. |
| `atomicWrites` | `bool` |  |
| `printErrors` | `bool` |  |
| `adapter` | `JsonAdapter` |  |
| `text()` | `string` |  |
| `data()` | `bytes` |  |
| `reload()` |  |  |
| `setText(text: string)` |  |  |
| `setData(data: bytes)` |  |  |
| `writeAdapter()` |  |  |
| `loaded()` | signal |  |
| `loadFailed(error: FileViewError)` | signal |  |
| `saved()` | signal |  |
| `saveFailed(error: FileViewError)` | signal |  |
| `fileChanged()` | signal | Someone else changed the file. |
| `adapterUpdated()` | signal | A property of the adapter changed. |

### Files

Questions about files, and small things done with them. Takes paths and file urls. Singleton.

| Name | Type | |
| --- | --- | --- |
| `exists(path: string)` | `bool` |  |
| `isFolder(path: string)` | `bool` |  |
| `list(folder: string, pattern?: string)` | `list<string>` | Names of the files in a folder, such as those that fit "*.json". |
| `makeFolder(path: string)` | `bool` | Makes a folder, with those above it. |
| `remove(file: string)` | `bool` | Deletes one file. |
| `mimeType(file: string)` | `string` | Such as "image/png", from what is in the file. |
| `base64(file: string)` | `string` |  |
| `imageSize(file: string)` | `size` | Width and height of a picture without loading it. |

### RegistryValue

A value in the registry, such as key "HKCU/Control Panel/Desktop" and name "WallPaper". It follows changes from outside.

| Name | Type | |
| --- | --- | --- |
| `key` | `string` |  |
| `name` | `string` | Empty is the default value of the key. |
| `value` | `var` | Undefined when it doesn't exist. Writing a whole number makes a DWORD, text a string. |
| `remove()` |  | Deletes the value. |

## Windows

### SystemStats

How busy the PC is, measured every `interval` milliseconds.

| Name | Type | |
| --- | --- | --- |
| `interval` | `int` |  |
| `running` | `bool` |  |
| `cpu` | `real`, read only | 0 to 1. |
| `gpu` | `real`, read only | 0 to 1, of the busiest engine. |
| `memoryUsed` | `real`, read only | Bytes. |
| `memoryTotal` | `real`, read only |  |
| `swapUsed` | `real`, read only |  |
| `swapTotal` | `real`, read only |  |
| `networkDown` | `real`, read only | Bytes per second. |
| `networkUp` | `real`, read only |  |
| `uptime` | `real`, read only | Seconds since Windows started. |

### WindowsTheme

Colours and wallpaper of Windows. Singleton.

| Name | Type | |
| --- | --- | --- |
| `dark` | `bool` | Dark mode of Windows and of apps. |
| `accentColor` | `color` |  |
| `wallpaper` | `string` | Path of the picture on the first screen. |
| `setWallpaper(path: string, screen?: ShellScreen)` |  | Without a screen on all of them. |
| `wallpaperOf(screen: ShellScreen)` | `string` |  |

### Explorer

The parts of the desktop that Explorer draws. Singleton.

| Name | Type | |
| --- | --- | --- |
| `taskbarVisible` | `bool` | Hides the taskbar on all screens. It comes back when the shell ends, also when it crashes. |
| `desktopIconsVisible` | `bool` |  |

### ScreenFilter

Warmer or darker colours on all screens, such as a night light. Gone when the shell ends. Singleton.

| Name | Type | |
| --- | --- | --- |
| `temperature` | `int` | Kelvin. 6500 leaves the colours alone, 3000 is a light bulb. |
| `brightness` | `real` | 0 to 1. Goes darker than the monitor can. |

### Secrets

Passwords and keys, in the Credential Manager of Windows. Only this user can read them. Singleton.

| Name | Type | |
| --- | --- | --- |
| `get(name: string)` | `string` | Empty when there's none. |
| `set(name: string, text: string)` | `bool` | Up to 2560 bytes. Empty text deletes it. |

### DesktopEntry

Something in the start menu. In DesktopEntries.applications.

| Name | Type | |
| --- | --- | --- |
| `id` | `string`, read only |  |
| `name` | `string`, read only |  |
| `icon` | `string`, read only | For Winshell.iconPath(). |
| `path` | `string`, read only | The program behind it. Empty for apps from the store. |
| `comment` | `string`, read only |  |
| `genericName` | `string`, read only |  |
| `categories` | `list<string>`, read only |  |
| `keywords` | `list<string>`, read only |  |
| `actions` | `list<string>`, read only |  |
| `runInTerminal` | `bool`, read only |  |
| `noDisplay` | `bool`, read only |  |
| `execute()` |  |  |
| `executeAsAdmin()` |  |  |

### DesktopEntries

What the start menu lists. Singleton.

| Name | Type | |
| --- | --- | --- |
| `applications` | `ObjectModel`, read only | By name. |
| `byId(id: string)` | `DesktopEntry` |  |
| `heuristicLookup(name: string)` | `DesktopEntry` | By id, name or the file of the program, such as `appId` of a window. |
| `refresh()` |  |  |

### WindowsIcons

Icons and mouse pointers of Windows itself. They stay when the shell ends, reset() brings the old ones back. Singleton.

| Name | Type | |
| --- | --- | --- |
| `changed` | `var`, read only | What was changed, with the picture it got. |
| `names` | `list<string>`, read only | Things that go by name: "this pc", "recycle bin", "cursor arrow" and so on. |
| `set(target: string, picture: string, hotspot?: point)` | `bool` | `target` is one of `names`, a shortcut, a folder, a drive such as "D:" or a file type such as ".txt". `picture` is an ico, svg, png, cur or ani. `hotspot` is the point a cursor clicks with, from 0 to 1. |
| `reset(target: string)` | `bool` |  |
| `resetAll()` |  |  |

### SystemTrayItem

An icon a program put in the notification area. In SystemTray.items.

| Name | Type | |
| --- | --- | --- |
| `id` | `string`, read only |  |
| `path` | `string`, read only |  |
| `title` | `string`, read only |  |
| `tooltipTitle` | `string`, read only |  |
| `icon` | `string`, read only |  |
| `menu` | `SystemTrayItem`, read only |  |
| `hasMenu` | `bool`, read only |  |
| `onlyMenu` | `bool`, read only |  |
| `tooltipDescription` | `string`, read only |  |
| `status` | `int`, read only |  |
| `activate()` |  | A left click. The program sees it at the cursor. |
| `secondaryActivate()` |  | A middle click. |
| `openMenu()` |  | A right click, which makes the program open its menu at the cursor. |
| `display(QtObject, int, int)` |  |  |

### SystemTray

The notification area. Explorer keeps showing the icons in its own as well. Singleton.

| Name | Type | |
| --- | --- | --- |
| `items` | `ObjectModel`, read only |  |

### Notification

What a program sent to the notification centre. In Notifications.model.

| Name | Type | |
| --- | --- | --- |
| `id` | `int`, read only |  |
| `appId` | `string`, read only |  |
| `appName` | `string`, read only |  |
| `appIcon` | `string`, read only |  |
| `summary` | `string`, read only |  |
| `body` | `string`, read only |  |
| `time` | `date`, read only |  |
| `tracked` | `bool` |  |
| `image` | `string`, read only |  |
| `actions` | `list<var>`, read only |  |
| `urgency` | `int`, read only |  |
| `expireTimeout` | `int`, read only |  |
| `hints` | `var`, read only |  |
| `dismiss()` |  | Also takes it out of the notification centre of Windows. |
| `expire()` |  |  |
| `activate()` |  | Opens the program that sent it. |
| `closed()` | signal |  |

### Notifications

The notification centre of Windows. Singleton.

| Name | Type | |
| --- | --- | --- |
| `model` | `ObjectModel`, read only | Newest first. |
| `allowed` | `bool`, read only | False until someone allows it. Settings, Privacy, Notifications. |
| `doNotDisturb` | `bool` | Windows doesn't show its own popups while it's on. They still arrive here. |
| `clear()` |  |  |
| `send(summary: string, body?: string, options?: var)` | `Notification` | One of the shell itself, that only the shell sees. `options` can have appName, icon, image, urgency from 0 to 2 and timeout in milliseconds. |
| `notification(notification: Notification)` | signal |  |

### PowerProfile

How Windows balances speed and power.

`PowerProfile.PowerSaver`, `PowerProfile.Balanced`, `PowerProfile.Performance`

### Power

Battery and power profile. Singleton.

State: `Power.Unknown`, `Power.Charging`, `Power.Discharging`, `Power.Empty`, `Power.FullyCharged`, `Power.PendingCharge`, `Power.PendingDischarge`

| Name | Type | |
| --- | --- | --- |
| `isPresent` | `bool`, read only |  |
| `isLaptopBattery` | `bool`, read only |  |
| `onBattery` | `bool`, read only |  |
| `percentage` | `real`, read only | 0 to 1. |
| `state` | `State`, read only |  |
| `timeToEmpty` | `real`, read only | Seconds, 0 while it isn't known. |
| `timeToFull` | `real`, read only |  |
| `changeRate` | `real`, read only | Watts going in or out. |
| `profile` | `PowerProfile` |  |
| `displayDevice` | `Power`, read only | For scripts written for Quickshell. |
| `devices` | `ObjectModel`, read only |  |
| `hasPerformanceProfile` | `bool`, read only |  |
| `healthPercentage` | `real` | What is left of the battery it was when new, 0 to 100. |
| `healthSupported` | `bool`, read only |  |
| `ready` | `bool`, read only |  |

### Session

Locks, signs out and turns the PC off. Singleton.

| Name | Type | |
| --- | --- | --- |
| `locked` | `bool`, read only |  |
| `userName` | `string`, read only |  |
| `hostName` | `string`, read only |  |
| `picture` | `string`, read only | File with the picture of the account. |
| `lock()` |  |  |
| `logout()` |  |  |
| `suspend()` |  |  |
| `hibernate()` |  |  |
| `reboot()` |  |  |
| `shutdown()` |  |  |
| `turnOffScreens()` |  | Until the next move of the mouse. |

### IdleMonitor

Says when nobody has touched mouse and keyboard for a while.

| Name | Type | |
| --- | --- | --- |
| `enabled` | `bool` |  |
| `timeout` | `real` | Seconds. |
| `respectInhibitors` | `bool` | Not while a program keeps the screen on, such as a video. |
| `isIdle` | `bool`, read only |  |

### IdleInhibitor

Keeps the screen on.

| Name | Type | |
| --- | --- | --- |
| `enabled` | `bool` |  |
| `window` | `QtObject` | For scripts written for Quickshell. |

## Sound and media

### AudioNode

Speakers, a microphone, or the sound of one program. In Audio.nodes.

| Name | Type | |
| --- | --- | --- |
| `id` | `string`, read only |  |
| `name` | `string`, read only |  |
| `description` | `string`, read only |  |
| `nickname` | `string`, read only |  |
| `isSink` | `bool`, read only |  |
| `isStream` | `bool`, read only | The sound of a program, not a device. |
| `icon` | `string`, read only |  |
| `processId` | `int`, read only |  |
| `volume` | `real` | 0 to 1. |
| `muted` | `bool` |  |
| `peak` | `real`, read only | How loud it is right now, 0 to 1. Measured each time it's read. |
| `audio` | `AudioNode`, read only |  |
| `ready` | `bool`, read only |  |
| `properties` | `var`, read only |  |

### Audio

Devices and programs that make sound. Singleton.

| Name | Type | |
| --- | --- | --- |
| `nodes` | `ObjectModel`, read only | Devices first, then programs. |
| `defaultAudioSink` | `AudioNode` | Null without speakers. Writing it picks others. |
| `defaultAudioSource` | `AudioNode` |  |
| `preferredDefaultAudioSink` | `AudioNode` |  |
| `preferredDefaultAudioSource` | `AudioNode` |  |
| `ready` | `bool`, read only |  |
| `microphoneInUse` | `bool`, read only | A program listens to the microphone. |

### AudioSpectrum

What the speakers play right now, as bars from low to high tones.

| Name | Type | |
| --- | --- | --- |
| `running` | `bool` |  |
| `bars` | `int` |  |
| `values` | `list<real>`, read only | 0 to 1 for each bar. Quiet music fills them as well as loud. |

### MediaPlayer

A program that plays music or a video. In Media.players.

State: `MediaPlayer.Stopped`, `MediaPlayer.Playing`, `MediaPlayer.Paused`

Loop: `MediaPlayer.None`, `MediaPlayer.Track`, `MediaPlayer.Playlist`

| Name | Type | |
| --- | --- | --- |
| `id` | `string`, read only |  |
| `identity` | `string`, read only | Name of the program. |
| `desktopEntry` | `string`, read only |  |
| `dbusName` | `string`, read only |  |
| `uniqueId` | `int`, read only | Another number for each track. |
| `icon` | `string`, read only |  |
| `trackTitle` | `string`, read only |  |
| `trackArtist` | `string`, read only |  |
| `trackAlbum` | `string`, read only |  |
| `trackAlbumArtist` | `string`, read only |  |
| `trackArtUrl` | `string`, read only |  |
| `position` | `real` | Seconds. Writing it seeks. |
| `length` | `real`, read only |  |
| `positionSupported` | `bool`, read only |  |
| `lengthSupported` | `bool`, read only |  |
| `playbackState` | `State`, read only |  |
| `isPlaying` | `bool`, read only |  |
| `canControl` | `bool`, read only |  |
| `canPlay` | `bool`, read only |  |
| `canPause` | `bool`, read only |  |
| `canTogglePlaying` | `bool`, read only |  |
| `canGoNext` | `bool`, read only |  |
| `canGoPrevious` | `bool`, read only |  |
| `canSeek` | `bool`, read only |  |
| `shuffle` | `bool` |  |
| `shuffleSupported` | `bool`, read only |  |
| `loopState` | `Loop` |  |
| `loopSupported` | `bool`, read only |  |
| `volumeSupported` | `bool`, read only | Windows has the volume of a program in its mixer, see Audio. |
| `play()` |  |  |
| `pause()` |  |  |
| `stop()` |  |  |
| `togglePlaying()` |  |  |
| `next()` |  |  |
| `previous()` |  |  |
| `seek(offset: real)` |  | By seconds from where it is. |

### Media

Everything that shows up in the media controls of Windows. Singleton.

| Name | Type | |
| --- | --- | --- |
| `players` | `ObjectModel`, read only |  |
| `activePlayer` | `MediaPlayer`, read only | The one the media keys would reach. Null when nothing plays. |

## Network

### WifiNetwork

A Wi-Fi network in reach. In Network.networks.

| Name | Type | |
| --- | --- | --- |
| `name` | `string`, read only |  |
| `signalStrength` | `real`, read only | 0 to 1. |
| `secure` | `bool`, read only | Needs a password. |
| `known` | `bool`, read only | Windows has the password. |
| `connected` | `bool`, read only |  |
| `connect(password?: string)` |  | The password is only needed for a network that isn't known. |
| `disconnect()` |  |  |
| `forget()` |  |  |
| `connectionFailed(reason: string)` | signal |  |

### Network

The connection in use, and Wi-Fi. Singleton.

Type: `Network.None`, `Network.Ethernet`, `Network.Wifi`, `Network.Other`

| Name | Type | |
| --- | --- | --- |
| `type` | `Type`, read only | The one the traffic goes through. |
| `name` | `string`, read only | Name of the Wi-Fi network or of the adapter. |
| `address` | `string`, read only |  |
| `online` | `bool`, read only | Whether it reaches the internet. |
| `signalStrength` | `real`, read only | 0 to 1. |
| `wifiAvailable` | `bool`, read only |  |
| `wifiEnabled` | `bool` |  |
| `networks` | `ObjectModel`, read only | Strongest first. Windows gives none without permission for the location. |
| `scan()` |  | Looks for networks. Takes a few seconds. |

### BluetoothDevice

A device that is paired, or was found while looking for them. In Bluetooth.devices.

| Name | Type | |
| --- | --- | --- |
| `id` | `string`, read only |  |
| `address` | `string`, read only |  |
| `name` | `string`, read only |  |
| `deviceName` | `string`, read only |  |
| `connected` | `bool`, read only |  |
| `paired` | `bool`, read only |  |
| `batteryAvailable` | `bool`, read only |  |
| `battery` | `real`, read only | 0 to 1. |
| `connect()` |  | Windows only lets programs connect headphones and speakers, others connect when they're switched on. |
| `disconnect()` |  |  |
| `pair()` |  |  |
| `forget()` |  | Unpairs it. |

### Bluetooth

The Bluetooth radio of the PC. Singleton.

| Name | Type | |
| --- | --- | --- |
| `available` | `bool`, read only |  |
| `enabled` | `bool` |  |
| `discovering` | `bool` | Also lists devices that aren't paired while it's on. |
| `devices` | `ObjectModel`, read only | Connected ones first. |
| `defaultAdapter` | `Bluetooth`, read only | For scripts written for Quickshell. |

## Data and looks

### ObjectModel

A list of objects as a model for views and, with `values`, for scripts. Comes from the services.

| Name | Type | |
| --- | --- | --- |
| `values` | `list<QtObject>`, read only |  |
| `count` | `int`, read only |  |
| `indexOf(object: QtObject)` | `int` |  |
| `get(index: int)` | `QtObject` |  |
| `objectInserted(object: QtObject, index: int)` | signal |  |
| `objectRemoved(object: QtObject, index: int)` | signal |  |

### ScriptModel

The same for values made by a script. Only what differs is inserted, removed or moved.

| Name | Type | |
| --- | --- | --- |
| `values` | `var` |  |
| `objectProp` | `string` | Property that tells whether two objects are the same one. Without it they have to be identical. |
| `count` | `int`, read only |  |

### ColorQuantizer

The main colours of a picture.

| Name | Type | |
| --- | --- | --- |
| `source` | `url` | A url or a path. |
| `depth` | `real` | Gives up to 2 to this power colours. |
| `rescaleSize` | `int` |  |
| `colors` | `list<color>`, read only | The most common first. |
| `counts` | `list<int>` | How many pixels each of them stands for. |
| `colorfulness` | `real` | From 0 for grey. A bright photo has 40 and more. |

### CalmSpot

The calmest part of a picture that fills a screen, for a clock on the wallpaper.

| Name | Type | |
| --- | --- | --- |
| `source` | `url` | A url or a path. |
| `screenSize` | `size` | The picture is cropped to this size, as Image.PreserveAspectCrop does. |
| `size` | `size` | How much room is needed. |
| `padding` | `int` | How far it stays away from the edges. |
| `busiest` | `bool` | Looks for the opposite. |
| `center` | `point` | The middle of the spot. |
| `color` | `color` | The colour there. |

### ClippingRectangle

A rectangle whose round corners cut what is in it.

Has `contents`, `color`, `border`, `radius`, `topLeftRadius`, `topRightRadius`, `bottomLeftRadius`, `bottomRightRadius`, `contentItem`.

| Name | Type | |
| --- | --- | --- |
| `contentInsideBorder` | `bool` |  |

### IconImage

An image that is square and sharp at any size.

Has `asynchronous`, `mipmap`, `status`, `backer`.

| Name | Type | |
| --- | --- | --- |
| `source` | `url` |  |
| `color` | `color` | What an SVG calls currentColor. Other pictures keep the colours they have. |
| `implicitSize` | `real` |  |

### WrapperItem

As large as the item in it and the margins around that.

| Name | Type | |
| --- | --- | --- |
| `child` | `Item` |  |
| `margin` | `real` |  |
| `topMargin` | `real` |  |
| `bottomMargin` | `real` |  |
| `leftMargin` | `real` |  |
| `rightMargin` | `real` |  |
| `resizeChild` | `bool` | false keeps the child at its own size. |

### WrapperMouseArea

A mouse area as large as the item in it and the margins around that.

Has `child`, `margin`, `topMargin`, `bottomMargin`, `leftMargin`, `rightMargin`, `resizeChild`.

### WrapperRectangle

A rectangle as large as the item in it and the margins around that.

Has `child`, `margin`, `topMargin`, `bottomMargin`, `leftMargin`, `rightMargin`, `resizeChild`.
