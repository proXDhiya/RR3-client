import QtQuick

// Choice row with a sliding highlight. model: [{value, label}], value: the selected value.
// onDark: draw for a dark background whatever the theme (used on the Home banner).
Rectangle {
    id: root
    property var model: []
    property var value
    property bool small: false
    property bool onDark: false
    signal picked(var value)
    activeFocusOnTab: true
    Accessible.role: Accessible.PageTabList
    Keys.onLeftPressed: if (index > 0) picked(model[index - 1].value)
    Keys.onRightPressed: if (index < model.length - 1) picked(model[index + 1].value)
    implicitWidth: row.implicitWidth + 6
    implicitHeight: small ? 30 : 36
    radius: Theme.radiusSm
    color: onDark ? "#0b1424" : Theme.bg2
    border.color: onDark ? "#22324b" : Theme.line
    readonly property color idleText: onDark ? "#a3b3ca" : Theme.muted
    readonly property color hoverText: onDark ? "#f2f4f7" : Theme.text

    readonly property int index: { for (let i = 0; i < model.length; i++) if (model[i].value === value) return i; return -1 }

    FocusRing {}
    Rectangle {
        id: pill
        visible: root.index >= 0
        property Item target: root.index >= 0 && rep.count > root.index ? rep.itemAt(root.index) : null
        x: target ? target.x + 3 : 3
        width: target ? target.width : 0
        y: 3; height: root.height - 6
        radius: Theme.radiusXs
        color: Theme.accent
        Behavior on x { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
        Behavior on width { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
    }
    Row {
        id: row
        x: 3; y: 3
        Repeater {
            id: rep
            model: root.model
            delegate: Item {
                required property var modelData
                required property int index
                width: lbl.implicitWidth + (root.small ? 22 : 28)
                height: root.height - 6
                Rectangle {
                    anchors.fill: parent; radius: Theme.radiusXs
                    color: ma.containsMouse && index !== root.index ? (root.onDark ? "#14ffffff" : Theme.hoverLayer) : "transparent"
                }
                Text {
                    id: lbl
                    anchors.centerIn: parent
                    text: modelData.label
                    color: index === root.index ? "white" : ma.containsMouse ? root.hoverText : root.idleText
                    font.family: Theme.body
                    font.pixelSize: root.small ? 12 : 13
                    font.weight: index === root.index ? Font.DemiBold : Font.Medium
                }
                MouseArea {
                    id: ma
                    anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                    onClicked: root.picked(modelData.value)
                }
            }
        }
    }
}
