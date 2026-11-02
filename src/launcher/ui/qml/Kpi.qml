import QtQuick

// Metric tile: caption, big value with unit, detail line and an optional sparkline.
Card {
    id: root
    property string caption
    property string value: ""
    property string unit
    property string detail
    property color tint: Theme.text
    property var spark: []
    property color sparkColor: Theme.cyan
    hoverable: false
    pad: 16
    implicitHeight: 122
    Column {
        anchors.fill: parent
        spacing: 4
        Text { text: root.caption.toUpperCase(); color: Theme.muted; font.family: Theme.body; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1.1 }
        Row {
            spacing: 5
            Text { text: root.value !== "" ? root.value : "No data"; color: root.value !== "" ? root.tint : Theme.dim; font.family: root.value !== "" ? Theme.display : Theme.body; font.pixelSize: root.value !== "" ? 28 : 16; font.weight: root.value !== "" ? Font.Bold : Font.Medium; height: 36; verticalAlignment: Text.AlignBottom
                   Behavior on color { enabled: !Theme.switching; ColorAnimation { duration: Theme.normal } } }
            Text { text: root.unit; visible: root.unit !== "" && root.value !== ""; color: Theme.muted; font.family: Theme.body
                   font.pixelSize: 13; font.weight: Font.DemiBold; anchors.baseline: parent.children[0].baseline }
        }
        Text { text: root.detail; color: Theme.dim; font.family: Theme.body; font.pixelSize: 12; elide: Text.ElideRight; width: parent.width }
    }
    LineChart {
        compact: true
        visible: root.spark.length > 1
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        anchors.margins: -8
        height: 34
        series: [{ label: "", color: root.sparkColor, values: root.spark }]
        opacity: 0.85
    }
}
