import QtQuick

// As large as the item in it and the margins around that.
Item {
    id: root

    default property Item child
    property real margin: 0
    property real topMargin: margin
    property real bottomMargin: margin
    property real leftMargin: margin
    property real rightMargin: margin
    // false keeps the child at its own size.
    property bool resizeChild: true

    implicitWidth: (child ? child.implicitWidth : 0) + leftMargin + rightMargin
    implicitHeight: (child ? child.implicitHeight : 0) + topMargin + bottomMargin

    Binding { target: root.child; property: "parent"; value: root }
    Binding { target: root.child; property: "x"; value: root.leftMargin }
    Binding { target: root.child; property: "y"; value: root.topMargin }
    Binding { target: root.child; property: "width"; value: root.width - root.leftMargin - root.rightMargin; when: root.resizeChild }
    Binding { target: root.child; property: "height"; value: root.height - root.topMargin - root.bottomMargin; when: root.resizeChild }
}
