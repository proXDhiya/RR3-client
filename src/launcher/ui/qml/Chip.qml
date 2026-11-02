import QtQuick

// Small coloured status label, optionally with a pulsing dot.
Rectangle {
    id: root
    property string text
    property color tint: Theme.muted
    property bool pulse: false
    implicitWidth: row.implicitWidth + 16
    implicitHeight: 22
    radius: Theme.radiusXs
    color: Theme.alpha(tint, Theme.dark ? 0.14 : 0.1)
    border.color: Theme.alpha(tint, 0.35)
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6
        Rectangle {
            visible: root.pulse
            width: 6; height: 6; radius: 3; color: root.tint
            anchors.verticalCenter: parent.verticalCenter
            SequentialAnimation on opacity {
                running: root.pulse; loops: Animation.Infinite
                NumberAnimation { to: 0.3; duration: 800; easing.type: Easing.InOutSine }
                NumberAnimation { to: 1; duration: 800; easing.type: Easing.InOutSine }
            }
        }
        Text {
            text: root.text; color: root.tint
            font.family: Theme.body; font.pixelSize: 11; font.weight: Font.DemiBold; font.letterSpacing: 0.5
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
