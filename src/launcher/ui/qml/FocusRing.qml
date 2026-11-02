import QtQuick

// Outline shown around a control that has keyboard focus (Tab).
Rectangle {
    property Item target: parent
    property real r: Theme.radiusSm
    anchors.fill: parent
    anchors.margins: -3
    radius: r + 3
    color: "transparent"
    border.width: 2
    border.color: Theme.accent
    visible: target && target.activeFocus
}
