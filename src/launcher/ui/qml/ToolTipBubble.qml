import QtQuick
import QtQuick.Controls.Basic as C

// Tooltip drawn in the window's top layer, so nothing covers or clips it. Appears after a short delay,
// above its parent (or to its right with side: "right") and stays inside the window.
C.ToolTip {
    id: tip
    property bool shown: false
    property string side: "top"
    visible: shown && text !== ""
    delay: Theme.tooltipDelay
    timeout: -1
    x: side === "right" ? parent.width + 8 : (parent.width - implicitWidth) / 2
    y: side === "right" ? (parent.height - implicitHeight) / 2 : -implicitHeight - 6
    margins: 6
    padding: 0
    topPadding: 6; bottomPadding: 6; leftPadding: 10; rightPadding: 10
    background: Rectangle { color: Theme.tooltip; radius: Theme.radiusXs }
    contentItem: Text { text: tip.text; color: "#f2f4f7"; font.family: Theme.body; font.pixelSize: 12; wrapMode: Text.WordWrap }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 100 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 80 } }
}
