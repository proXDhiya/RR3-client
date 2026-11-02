import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic as C

// Large read-only viewer over the whole window: one file of a career. Esc or Close to leave.
Item {
    id: root
    property string title
    property string subtitle
    property string kind
    property string note
    property string text
    parent: (typeof C.Overlay !== "undefined" && C.Overlay.overlay) ? C.Overlay.overlay : Window.contentItem
    anchors.fill: parent
    visible: opacity > 0
    opacity: 0
    z: 500
    Behavior on opacity { NumberAnimation { duration: Theme.normal } }
    function open() { opacity = 1; forceActiveFocus() }
    function close() { opacity = 0 }
    Keys.onEscapePressed: close()

    Rectangle { anchors.fill: parent; color: Theme.overlay; MouseArea { anchors.fill: parent; onClicked: root.close() } }
    Rectangle {
        anchors.fill: parent; anchors.margins: Math.min(48, parent.width * 0.04)
        radius: Theme.radius; color: Theme.panel; border.color: Theme.lineHi
        MouseArea { anchors.fill: parent }
        Item {
            id: head
            x: Theme.s6; y: Theme.s5; width: parent.width - 2 * Theme.s6; height: 52
            Column {
                width: parent.width - closeBtn.width - copyBtn.width - 24; spacing: 4
                Row { spacing: Theme.s3
                    Text { text: root.title; color: Theme.text; font.family: Theme.display; font.pixelSize: 19; font.weight: Font.Bold }
                    Chip { text: root.kind.toUpperCase(); tint: root.kind === "binary" ? Theme.amber : Theme.accentText; anchors.verticalCenter: parent.verticalCenter } }
                Text { text: root.subtitle + (root.note ? "   ·   " + root.note : ""); color: Theme.muted; font.family: Theme.body; font.pixelSize: 13
                       width: parent.width; elide: Text.ElideRight }
            }
            IconBtn { id: copyBtn; anchors.right: closeBtn.left; anchors.rightMargin: 4; icon: "copy"; tip: "Copy everything"
                      onClicked: { backend.copyText(root.text); win.toast("ok", "Copied to the clipboard.") } }
            IconBtn { id: closeBtn; anchors.right: parent.right; icon: "close"; tip: "Close (Esc)"; onClicked: root.close() }
        }
        TextViewer {
            anchors.top: head.bottom; anchors.topMargin: Theme.s3; anchors.bottom: parent.bottom; anchors.bottomMargin: Theme.s6
            x: Theme.s6; width: parent.width - 2 * Theme.s6
            text: root.text
            mode: root.kind === "json" ? "json" : root.kind === "binary" ? "hex" : "plain"
        }
    }
}
