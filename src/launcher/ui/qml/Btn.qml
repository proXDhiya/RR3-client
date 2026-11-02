import QtQuick

// Button. kind: "primary", "secondary", "ghost", "danger".
// `available: false` greys it out but keeps it hoverable, so its tooltip can say why it is unavailable.
// Keyboard: Tab to focus, Enter or Space to press.
Item {
    id: root
    property string text
    property string icon
    property string kind: "secondary"
    property bool small: false
    property string tip
    property bool available: true
    signal clicked()
    implicitWidth: row.implicitWidth + (small ? 24 : 32)
    implicitHeight: small ? 32 : 40
    activeFocusOnTab: available
    Accessible.role: Accessible.Button
    Accessible.name: text || tip
    Keys.onReturnPressed: if (available) clicked()
    Keys.onEnterPressed: if (available) clicked()
    Keys.onSpacePressed: if (available) clicked()

    Rectangle {
        id: bgRect
        anchors.fill: parent
        radius: Theme.radiusSm
        opacity: root.available ? 1 : Theme.disabledOpacity
        color: root.kind === "primary" ? Theme.accent
             : root.kind === "secondary" ? Theme.cardHi
             : "transparent"
        border.width: root.kind === "secondary" || root.kind === "danger" ? 1 : 0
        border.color: root.kind === "danger" ? Theme.alpha(Theme.red, 0.45) : Theme.line
        Rectangle {                                   // state layer
            anchors.fill: parent; radius: parent.radius
            color: !root.available ? "transparent"
                 : area.pressed ? (root.kind === "primary" ? "#26ffffff" : Theme.pressLayer)
                 : area.containsMouse ? (root.kind === "primary" ? "#1affffff" : root.kind === "danger" ? Theme.alpha(Theme.red, 0.1) : Theme.hoverLayer)
                 : "transparent"
            Behavior on color { enabled: !Theme.switching; ColorAnimation { duration: Theme.fast } }
        }
        Row {
            id: row
            anchors.centerIn: parent
            spacing: Theme.s2
            Icon {
                visible: root.icon !== ""
                name: root.icon
                size: root.small ? 15 : 17
                anchors.verticalCenter: parent.verticalCenter
                color: label.color
            }
            Text {
                id: label
                text: root.text
                visible: text !== ""
                font.family: Theme.body
                font.pixelSize: root.small ? 13 : 14
                font.weight: root.kind === "primary" ? Font.DemiBold : Font.Medium
                color: root.kind === "primary" ? "white" : root.kind === "danger" ? Theme.red : Theme.text
                anchors.verticalCenter: parent.verticalCenter
            }
        }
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
