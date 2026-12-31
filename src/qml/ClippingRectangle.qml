import QtQuick
import QtQuick.Effects

// A rectangle whose round corners cut what is in it.
Item {
    id: root

    default property alias contents: content.data
    property alias color: background.color
    property alias border: outline.border
    property alias radius: background.radius
    property alias topLeftRadius: background.topLeftRadius
    property alias topRightRadius: background.topRightRadius
    property alias bottomLeftRadius: background.bottomLeftRadius
    property alias bottomRightRadius: background.bottomRightRadius
    property bool contentInsideBorder: true
    readonly property alias contentItem: content

    Rectangle {
        id: background
        anchors.fill: parent
    }
    Item {
        anchors.fill: parent
        layer.enabled: true
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }

        Item {
            id: content
            anchors.fill: parent
            anchors.margins: root.contentInsideBorder ? root.border.width : 0
        }
    }
    Rectangle {
        id: mask
        anchors.fill: parent
        radius: root.radius
        topLeftRadius: root.topLeftRadius
        topRightRadius: root.topRightRadius
        bottomLeftRadius: root.bottomLeftRadius
        bottomRightRadius: root.bottomRightRadius
        visible: false
        layer.enabled: true
    }
    Rectangle {
        id: outline
        anchors.fill: parent
        color: "transparent"
        border.width: 0
        radius: root.radius
        topLeftRadius: root.topLeftRadius
        topRightRadius: root.topRightRadius
        bottomLeftRadius: root.bottomLeftRadius
        bottomRightRadius: root.bottomRightRadius
    }
}
