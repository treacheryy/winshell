import QtQuick

// After a reload, or with the errors when it failed.
Window {
    id: notice

    required property string heading
    required property string message
    required property bool error

    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool | Qt.WindowDoesNotAcceptFocus
    color: "transparent"
    x: Screen.virtualX + 24
    y: Screen.virtualY + 64
    width: Math.min(760, Math.max(title.implicitWidth, text.implicitWidth) + 40)
    height: column.implicitHeight + 28
    visible: true

    Rectangle {
        anchors.fill: parent
        radius: 10
        color: notice.error ? "#2b1517" : "#15201a"
        border.color: notice.error ? "#c4535b" : "#3f8f5f"

        Column {
            id: column
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14; leftMargin: 20; rightMargin: 20 }
            spacing: 8

            Text { id: title; text: notice.heading; color: "white"; font { pixelSize: 14; weight: Font.DemiBold } }
            Text {
                id: text
                width: parent.width
                visible: notice.message
                text: notice.message
                textFormat: Text.PlainText
                color: "#e6c9cb"
                wrapMode: Text.Wrap
                font { family: "Cascadia Mono"; pixelSize: 12 }
            }
        }
        HoverHandler { id: hover }
        TapHandler { onTapped: notice.close() }
    }
    Timer { interval: notice.error ? 15000 : 1200; running: !hover.hovered; onTriggered: notice.close() }
}
