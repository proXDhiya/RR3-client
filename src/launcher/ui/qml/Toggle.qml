import QtQuick

// On/off switch. Keyboard: Tab, then Space.
Item {
    id: root
    property bool checked: false
    signal toggled(bool checked)
    width: 42; height: 24
    activeFocusOnTab: true
    Accessible.role: Accessible.CheckBox
    Accessible.checked: checked
    function flip() { checked = !checked; toggled(checked) }
    Keys.onSpacePressed: flip()
    Keys.onReturnPressed: flip()
    Rectangle {
        anchors.fill: parent; radius: Theme.radiusSm
        color: root.checked ? (ma.containsMouse ? Theme.accentHover : Theme.accent) : (ma.containsMouse ? Theme.trackHover : Theme.track)
        Behavior on color { enabled: !Theme.switching; ColorAnimation { duration: Theme.normal } }
    }
    Rectangle {
        width: 18; height: 18; radius: Theme.radiusXs; y: 3
        x: root.checked ? root.width - width - 3 : 3
        color: "white"
        Behavior on x { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
    }
    FocusRing {}
    MouseArea {
        id: ma
        anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
        onClicked: root.flip()
    }
}
