import QtQuick

// Left rail entry. compact: icon only (the label shows as a tooltip).
Item {
    id: root
    property string icon
    property string text
    property string key
    property bool active: false
    property bool badge: false
    property bool compact: false
    signal clicked()
    activeFocusOnTab: true
    Accessible.role: Accessible.PageTab
    Accessible.name: text
    Keys.onReturnPressed: clicked()
    Keys.onSpacePressed: clicked()
    objectName: "nav-" + text.toLowerCase()
    width: parent ? parent.width : 200
    height: 44
    Rectangle {
        anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
        radius: Theme.radiusSm
        color: root.active ? Theme.cardHi : ma.containsMouse ? Theme.hoverLayer : "transparent"
        FocusRing { target: root }
        Behavior on color { enabled: !Theme.switching; ColorAnimation { duration: Theme.fast } }
        Rectangle { visible: root.active; width: 3; height: 18; radius: 2; color: Theme.accent; x: 0; anchors.verticalCenter: parent.verticalCenter }
    }
    Icon {
        x: root.compact ? (root.width - width) / 2 : 26; anchors.verticalCenter: parent.verticalCenter
        name: root.icon; size: 19
        color: root.active ? Theme.accentText : ma.containsMouse ? Theme.text : Theme.muted
    }
    Text {
        visible: !root.compact
        x: 58; anchors.verticalCenter: parent.verticalCenter
        text: root.text
        color: root.active || ma.containsMouse ? Theme.text : Theme.muted
        font.family: Theme.body; font.pixelSize: 14; font.weight: root.active ? Font.DemiBold : Font.Medium
    }
    Rectangle {
        visible: root.badge
        width: 8; height: 8; radius: 4; color: Theme.green
        x: root.compact ? root.width - 22 : root.width - 32; y: root.compact ? 10 : (root.height - height) / 2
        SequentialAnimation on opacity { running: root.badge; loops: Animation.Infinite
            NumberAnimation { to: 0.3; duration: 800 } NumberAnimation { to: 1; duration: 800 } }
    }
    Text {
        visible: ma.containsMouse && !root.badge && !root.compact
        text: root.key
        anchors.right: parent.right; anchors.rightMargin: 24; anchors.verticalCenter: parent.verticalCenter
        color: Theme.dim; font.family: Theme.mono; font.pixelSize: 11
    }
    MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.clicked() }
    ToolTipBubble { text: root.text; side: "right"; shown: root.compact && ma.containsMouse }
}
