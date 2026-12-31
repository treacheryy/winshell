import QtQuick
import Winshell

// While there is no shell.qml yet.
FloatingWindow {
    id: welcome

    readonly property string docs: "https://github.com/treacheryy/winshell/blob/main/docs/"
    readonly property string folder: Winshell.shellDir.replace(/\//g, "\\").replace(Winshell.env("USERPROFILE"), "~")

    title: "winshell"
    titleBar: false
    implicitWidth: 600
    implicitHeight: 390
    minimumSize: Qt.size(600, 390)
    maximumSize: Qt.size(600, 390)
    color: "#0e0e11"
    onClosed: Winshell.quit()

    component Words: Text {
        color: "#a4a4b0"
        font { family: "Segoe UI Variable Text"; pixelSize: 15 }
    }
    component Link: Rectangle {
        id: link
        property string name
        property string about
        property string target
        width: 254
        height: 66
        radius: 10
        color: hover.hovered ? "#212128" : "#17171b"
        border.color: activeFocus ? "#5b5bf6" : "#26262d"
        activeFocusOnTab: true
        Accessible.role: Accessible.Link
        Accessible.name: name
        Accessible.onPressAction: Winshell.open(target)
        Keys.onReturnPressed: Winshell.open(target)
        Words { x: 16; y: 12; text: link.name; color: "white"; font.weight: Font.DemiBold }
        Words { x: 16; y: 35; text: link.about; font.pixelSize: 13 }
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: Winshell.open(link.target) }
    }

    Item {
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: Winshell.quit()

        Image { x: 40; y: 44; width: 60; height: 60; sourceSize: Qt.size(120, 120); source: "winshell.svg" }
        Text {
            id: name
            x: 116
            y: 40
            text: "winshell"
            color: "white"
            font { family: "Segoe UI Variable Display"; pixelSize: 38; weight: Font.Bold }
        }
        Words { anchors { left: name.right; leftMargin: 10; baseline: name.baseline } text: Winshell.version; color: "#6c6c78" }
        Words { x: 118; y: 88; text: "Whatever you write in QML is your desktop." }

        Words {
            x: 40
            y: 144
            width: 520
            lineHeight: 1.35
            textFormat: Text.StyledText
            text: `Nothing is set up. Put a <font color="#ffffff">shell.qml</font> into <a href="folder">${welcome.folder}</a> and it starts.`
            linkColor: "#8f8fff"
            wrapMode: Text.Wrap
            onLinkActivated: if (Files.makeFolder(Winshell.shellDir)) Winshell.open(Winshell.shellDir)
            HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
        }

        Grid {
            anchors { left: parent.left; bottom: parent.bottom; margins: 40 }
            columns: 2
            spacing: 12
            Link { name: "Guide"; about: "Windows, keys, sound, files"; target: welcome.docs + "guide.md" }
            Link { name: "Types"; about: "All there is, in one list"; target: welcome.docs + "types.md" }
            Link { name: "Coming from Quickshell"; about: "What has another name here"; target: welcome.docs + "quickshell.md" }
            Link { name: "GitHub"; about: "Code and issues"; target: "https://github.com/treacheryy/winshell" }
        }
    }
}
