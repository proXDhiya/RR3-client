import QtQuick

// Horizontal slider 0..max with a filled track.
Item {
    id: root
    property real value: 0
    property real max: 100
    signal moved(real value)
    implicitWidth: 300; implicitHeight: 24
    Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 6; radius: 3; color: Theme.track }
    Rectangle { anchors.verticalCenter: parent.verticalCenter; height: 6; radius: 3; width: knob.x + knob.width / 2; color: Theme.accent }
    Rectangle {
        id: knob
        width: 16; height: 16; radius: Theme.radiusXs
        anchors.verticalCenter: parent.verticalCenter
        x: (root.width - width) * Math.max(0, Math.min(1, root.value / root.max))
        color: "white"
        border.color: Theme.lineHi
    }
    MouseArea {
        anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
        function set(mx) { root.value = Math.round(Math.max(0, Math.min(1, mx / width)) * root.max); root.moved(root.value) }
        onPressed: (m) => set(m.x)
        onPositionChanged: (m) => { if (pressed) set(m.x) }
    }
}
