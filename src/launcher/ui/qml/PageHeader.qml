import QtQuick

// Page title + subtitle with actions on the right; the actions move below the title when there is no room.
Item {
    id: root
    property string title
    property string subtitle
    default property alias actions: actionRow.data
    property bool scrolled: false                 // content scrolled under the header: show the divider
    property real bleed: 0                        // how far the divider reaches past the header's sides
    readonly property bool wide: width >= Math.min(titleBlock.implicitWidth, 420) + actionRow.implicitW + 32
    width: parent ? parent.width : 600
    height: wide ? Math.max(titleBlock.height, actionRow.height) : titleBlock.height + 14 + actionRow.height
    Rectangle {
        x: -root.bleed; y: root.height + 15
        width: root.width + 2 * root.bleed; height: 1
        color: Theme.line
        opacity: root.scrolled ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.normal } }
    }
    Column {
        id: titleBlock
        width: root.wide ? root.width - actionRow.width - 32 : root.width
        spacing: 4
        Text { text: root.title; color: Theme.text; font.family: Theme.display; font.pixelSize: root.width < 600 ? 24 : 28; font.weight: Font.Bold
               width: parent.width; elide: Text.ElideRight }
        Text { text: root.subtitle; visible: text !== ""; color: Theme.muted; font.family: Theme.body; font.pixelSize: 14
               width: parent.width; wrapMode: Text.WordWrap }
    }
    Flow {
        id: actionRow
        spacing: 10
        width: root.wide ? implicitW : root.width
        readonly property real implicitW: { let w = 0; for (let i = 0; i < children.length; ++i) if (children[i].visible) w += children[i].width + spacing; return Math.max(0, w - spacing) }
        x: root.wide ? root.width - width : 0
        y: root.wide ? (titleBlock.height - height) / 2 : titleBlock.height + 14
    }
}
