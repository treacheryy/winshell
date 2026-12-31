import QtQuick

// A rectangle as large as the item in it and the margins around that.
Rectangle {
    id: root

    default property alias child: inner.child
    property alias margin: inner.margin
    property alias topMargin: inner.topMargin
    property alias bottomMargin: inner.bottomMargin
    property alias leftMargin: inner.leftMargin
    property alias rightMargin: inner.rightMargin
    property alias resizeChild: inner.resizeChild

    implicitWidth: inner.implicitWidth + 2 * border.width
    implicitHeight: inner.implicitHeight + 2 * border.width

    WrapperItem {
        id: inner
        anchors.fill: parent
        anchors.margins: root.border.width
    }
}
