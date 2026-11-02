import QtQuick

// A settings card: icon, title and subtitle, then its rows.
Card {
    id: sec
    property string icon
    property string title
    property string subtitle
    default property alias rows: rowsCol.data
    width: parent.width
    height: rowsCol.implicitHeight + 92
    Column {
        anchors.fill: parent
        spacing: 18
        Row {
            spacing: 12
            Rectangle { width: 36; height: 36; radius: Theme.radiusSm; color: Theme.accentSoft
                Icon { anchors.centerIn: parent; name: sec.icon; size: 18; color: Theme.accentText } }
            Column { anchors.verticalCenter: parent.verticalCenter; spacing: 2
                Text { text: sec.title; color: Theme.text; font.family: Theme.display; font.pixelSize: 16; font.weight: Font.Bold }
                Text { text: sec.subtitle; color: Theme.muted; font.family: Theme.body; font.pixelSize: 13 } }
        }
        Column { id: rowsCol; width: parent.width; spacing: 16 }
    }
}
