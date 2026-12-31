import QtQuick

// An image that is square and sharp at any size.
Item {
    id: root

    property url source
    // What an SVG calls currentColor. Other pictures keep the colours they have.
    property color color: "black"
    property alias asynchronous: image.asynchronous
    property alias mipmap: image.mipmap
    readonly property alias status: image.status
    readonly property alias backer: image
    property real implicitSize: 24

    implicitWidth: implicitSize
    implicitHeight: implicitSize

    Image {
        id: image

        readonly property real side: Math.min(root.width, root.height)

        anchors.centerIn: parent
        width: side
        height: side
        source: /^image:\/\/icon\/.*\.svg\?/i.test(root.source) ? `${root.source}&color=${String(root.color).slice(1)}` : root.source
        sourceSize: Qt.size(side, side)
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        mipmap: true
        // Keeps the old picture until the new one is there.
        retainWhileLoading: true
    }
}
