import QtQuick

// Square icon-only button; always has a tooltip (its label). `available: false` greys it out but the
// tooltip still explains. Keyboard: Tab, then Enter or Space.
Item {
    id: root
    property string icon
    property string tip
    property bool danger: false
    property bool active: false
    property bool available: true
    property real size: 34
    signal clicked()
    width: size; height: size
    activeFocusOnTab: available
    Accessible.role: Accessible.Button
    Accessible.name: tip
    Keys.onReturnPressed: if (available) clicked()
    Keys.onSpacePressed: if (available) clicked()
    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusSm
        color: root.active ? Theme.accentSoft : "transparent"
        Rectangle {
            anchors.fill: parent; radius: parent.radius
            color: !root.available ? "transparent" : area.pressed ? Theme.pressLayer
                 : area.containsMouse ? (root.danger ? Theme.alpha(Theme.red, 0.12) : Theme.hoverLayer) : "transparent"
            Behavior on color { enabled: !Theme.switching; ColorAnimation { duration: Theme.fast } }
        }
    }
    Icon {
        anchors.centerIn: parent
        name: root.icon
        size: 17
        opacity: root.available ? 1 : Theme.disabledOpacity
        color: root.active ? Theme.accentText : root.danger && area.containsMouse && root.available ? Theme.red
             : area.containsMouse ? Theme.text : Theme.muted
    }
    FocusRing {}
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: root.available ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: if (root.available) root.clicked()
    }
    ToolTipBubble { text: root.tip; shown: area.containsMouse }
}
