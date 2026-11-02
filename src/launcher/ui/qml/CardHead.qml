import QtQuick

// Card title row: icon, caps label, optional link on the right.
Item {
    id: root
    property string icon
    property string title
    property string link
    property color linkColor: Theme.muted
    width: parent ? parent.width : 200
    height: 22
    Row {
        spacing: 8
        anchors.verticalCenter: parent.verticalCenter
        Icon { name: root.icon; size: 15; color: Theme.muted; anchors.verticalCenter: parent.verticalCenter; visible: root.icon !== "" }
        Text {
            text: root.title.toUpperCase()
            color: Theme.muted; font.family: Theme.body; font.pixelSize: 11; font.weight: Font.Bold
            font.letterSpacing: 1.2
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    Row {
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: 4
        visible: root.link !== ""
        Text { text: root.link; color: root.linkColor; font.family: Theme.body; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
        Icon { name: "arrow"; size: 13; color: root.linkColor; anchors.verticalCenter: parent.verticalCenter }
    }
}
