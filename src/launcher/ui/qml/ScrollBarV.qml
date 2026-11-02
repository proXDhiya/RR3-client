import QtQuick
import QtQuick.Controls.Basic as C

// Slim vertical scrollbar: shows while scrolling or when the pointer is near it.
C.ScrollBar {
    id: sb
    policy: C.ScrollBar.AsNeeded
    width: 10
    padding: 2
    minimumSize: 0.06
    contentItem: Rectangle {
        implicitWidth: 6
        radius: 3
        color: sb.pressed ? Theme.muted : sb.hovered ? Theme.dim : Theme.alpha(Theme.dim, 0.6)
        opacity: sb.active || sb.hovered ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
    }
    background: Item {}
}
