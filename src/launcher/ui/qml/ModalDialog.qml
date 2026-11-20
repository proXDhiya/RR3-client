import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic as C

// Centered dialog over a dimmed backdrop. Call open(); closes on Esc or Cancel.
Item {
    id: root
    property string title
    property string message
    property string confirmText: "OK"
    property string confirmKind: "primary"
    property bool showCancel: true
    property string altText                        // optional third button (between Cancel and the main one)
    property bool withName: false
    property bool withNotes: false
    property bool withServer: false                // a server's address
    property bool confirmAvailable: true
    property bool altAvailable: true
    default property alias content: extra.data     // more of the dialog, under its fields
    property alias name: nameField.text
    property alias notes: notesField.text
    property alias server: serverField.text
    signal confirmed()
    signal alt()
    signal serverAccepted()                        // Enter in the address field
    parent: (typeof C.Overlay !== "undefined" && C.Overlay.overlay) ? C.Overlay.overlay : Window.contentItem                    // above the whole window, title bar and rail included
    anchors.fill: parent
    visible: opacity > 0
    opacity: 0
    z: 500
    Behavior on opacity { NumberAnimation { duration: Theme.normal } }
    function open() { opacity = 1; forceActiveFocus(); if (withName) Qt.callLater(nameField.focusField); else if (withServer) Qt.callLater(serverField.focusField) }
    function close() { opacity = 0 }
    Keys.onEscapePressed: close()

    Rectangle { anchors.fill: parent; color: Theme.overlay; MouseArea { anchors.fill: parent; onClicked: root.close() } }
    Rectangle {
        id: box
        anchors.centerIn: parent
        width: Math.min(440, root.width - 40)
        height: col.implicitHeight + 48
        radius: Theme.radius
        color: Theme.panel
        border.color: Theme.lineHi
        MouseArea { anchors.fill: parent }
        Column {
            id: col
            x: 24; y: 24; width: parent.width - 48
            spacing: 14
            Text { text: root.title; color: Theme.text; font.family: Theme.display; font.pixelSize: 19; font.weight: Font.Bold; width: parent.width; wrapMode: Text.WordWrap }
            Text { visible: root.message !== ""; text: root.message; color: Theme.muted; font.family: Theme.body; font.pixelSize: 14
                   width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.25 }
            Field { id: nameField; visible: root.withName; width: parent.width; placeholder: "Name"; onAccepted: root.accept() }
            Field { id: serverField; visible: root.withServer; width: parent.width; placeholder: "Server address, for example https://rr3.example.org"
                    onAccepted: root.serverAccepted() }
            Field { id: notesField; visible: root.withNotes; width: parent.width; multiline: true; placeholder: "Notes (optional)" }
            Column { id: extra; width: parent.width; spacing: 10; visible: children.length > 0 }
            Item { width: 1; height: 4 }
            Row {
                anchors.right: parent.right
                spacing: 10
                Btn { visible: root.showCancel; text: "Cancel"; kind: "ghost"; onClicked: root.close() }
                Btn { visible: root.altText !== ""; text: root.altText; kind: "secondary"; available: root.altAvailable; onClicked: { root.close(); root.alt() } }
                Btn { text: root.confirmText; kind: root.confirmKind; available: root.confirmAvailable; onClicked: root.accept() }
            }
        }
    }
    function accept() { if (!confirmAvailable) return; close(); confirmed() }
}
