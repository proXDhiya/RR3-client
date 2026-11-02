import QtQuick

// Panel with a thin border; with `hoverable` its border and background brighten slightly under the mouse.
Rectangle {
    id: root
    property bool hoverable: false
    property bool hovered: hover.hovered
    default property alias content: inner.data
    property int pad: 20
    signal clicked()
    color: hoverable && hovered ? Theme.cardHover : Theme.card
    radius: Theme.radius
    border.width: 1
    border.color: hoverable && hovered ? Theme.lineHi : Theme.line
    Behavior on color { enabled: !Theme.switching; ColorAnimation { duration: Theme.fast } }
    HoverHandler { id: hover; cursorShape: root.hoverable ? Qt.PointingHandCursor : Qt.ArrowCursor }
    TapHandler { enabled: root.hoverable; onTapped: root.clicked() }
    Item { id: inner; anchors.fill: parent; anchors.margins: root.pad }
}
