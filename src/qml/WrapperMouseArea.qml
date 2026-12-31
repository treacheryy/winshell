import QtQuick

// A mouse area as large as the item in it and the margins around that.
MouseArea {
    id: root

    default property alias child: inner.child
    property alias margin: inner.margin
    property alias topMargin: inner.topMargin
    property alias bottomMargin: inner.bottomMargin
    property alias leftMargin: inner.leftMargin
    property alias rightMargin: inner.rightMargin
    property alias resizeChild: inner.resizeChild

    implicitWidth: inner.implicitWidth
    implicitHeight: inner.implicitHeight

    WrapperItem {
        id: inner
        anchors.fill: parent
    }
}
