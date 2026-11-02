import QtQuick

// Label (and hint) on the left, control on the right; label above control when the row is narrow.
// Controls inside are vertically centred in a box of `controlH`.
Item {
    id: sr
    property string label
    property string hint
    property real controlH: 40
    default property alias control: holder.data
    readonly property bool stacked: width < 640
    width: parent ? parent.width : 400
    height: stacked ? labels.implicitHeight + 10 + controlH : Math.max(controlH, labels.implicitHeight)
    Column {
        id: labels
        width: sr.stacked ? sr.width : sr.width * 0.42
        y: sr.stacked ? 0 : (sr.height - implicitHeight) / 2
        spacing: 3
        Text { text: sr.label; color: Theme.text; font.family: Theme.body; font.pixelSize: 14; font.weight: Font.Medium; width: parent.width; wrapMode: Text.WordWrap }
        Text { visible: sr.hint !== ""; text: sr.hint; color: Theme.dim; font.family: Theme.body; font.pixelSize: 12; width: parent.width; wrapMode: Text.WordWrap }
    }
    Item {
        id: holder
        x: sr.stacked ? 0 : sr.width * 0.45
        y: sr.stacked ? labels.implicitHeight + 10 : (sr.height - sr.controlH) / 2
        width: sr.stacked ? sr.width : sr.width * 0.55
        height: sr.controlH
    }
}
