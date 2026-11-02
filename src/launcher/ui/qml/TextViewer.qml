import QtQuick
import QtQuick.Controls.Basic as C

// Read-only text viewer, like an editor: line numbers, scrolling in both directions, mouse selection,
// Ctrl+A / Ctrl+C, right-click menu, and colouring (mode: "log", "console", "net", "json", "hex", "plain").
Rectangle {
    id: root
    property string text
    property string mode: "plain"
    property string term                          // highlighted search term
    property bool followEnd: false                // keep the last line in view when text grows
    property bool wrap: false
    radius: Theme.radius
    color: Theme.logBg
    border.color: Theme.line
    clip: true

    readonly property int lineCount: shown === "" ? 0 : edit.lineCount
    readonly property real lineH: lineCount > 0 && edit.contentHeight > 0 && !wrap ? edit.contentHeight / lineCount : Math.ceil(fm.lineSpacing)   // the editor's own line pitch
    FontMetrics { id: fm; font.family: Theme.mono; font.pixelSize: 12 }

    function colors() {
        return { text: String(Theme.text), dim: String(Theme.dim), warn: String(Theme.amber), error: String(Theme.red),
                 ok: String(Theme.green), key: String(Theme.accentText), value: String(Theme.logText), match: String(Theme.alpha(Theme.amber, 0.35)) }
    }
    function toEnd() { flick.contentY = Math.max(0, flick.contentHeight - flick.height) }

    // The text and its colouring are brought up to date in one go, and only while the viewer is on screen.
    // A text that only grew (a live log) is appended, so the layout, the scroll position and the selection stay.
    property string shown: ""                     // what the editor holds
    property string styled: ""                    // the colouring it has (mode, term, theme)
    property bool stale: true
    function refresh() {
        if (!visible) { stale = true; return }
        stale = false
        const t = root.text, style = mode + "\n" + term + "\n" + Theme.dark
        if (style !== styled) {
            if (t !== shown) { edit.text = ""; shown = "" }      // recolour an empty document, not the old text
            backend.highlight(edit, mode, colors(), term)
            styled = style
        }
        if (t === shown) return
        const k = shown === "" ? -1 : shown.indexOf(t.slice(0, 400))
        if (k >= 0 && t.startsWith(shown.slice(k))) {            // grew (and maybe dropped lines from the top)
            if (k > 0) edit.remove(0, k)
            edit.insert(edit.length, t.slice(shown.length - k))
        } else {
            edit.text = t
        }
        shown = t
        if (followEnd) Qt.callLater(toEnd)
    }
    onTextChanged: Qt.callLater(refresh)
    onModeChanged: Qt.callLater(refresh)
    onTermChanged: Qt.callLater(refresh)
    onVisibleChanged: if (visible && stale) Qt.callLater(refresh)
    Connections { target: Theme; function onDarkChanged() { Qt.callLater(root.refresh) } }
    Component.onCompleted: refresh()

    Rectangle {                                   // line numbers
        id: gutter
        width: Math.max(44, String(root.lineCount).length * 8 + 22)
        height: parent.height
        color: Theme.alpha(Theme.bg2, 0.6)
        radius: root.radius
        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.line }
        Item {
            anchors.fill: parent; anchors.topMargin: 8; clip: true
            Text {                                 // only the numbers in view (a 6000-line text item would not render)
                readonly property int first: Math.max(0, Math.floor(flick.contentY / root.lineH))
                readonly property int count: Math.ceil(gutter.height / root.lineH) + 2
                y: first * root.lineH - flick.contentY
                width: gutter.width - 12
                horizontalAlignment: Text.AlignRight
                text: { let s = []; for (let i = first + 1; i <= Math.min(root.lineCount, first + count); i++) s.push(i); return s.join("\n") }
                font: fm.font; color: Theme.dim
                lineHeightMode: Text.FixedHeight; lineHeight: root.lineH
                visible: !root.wrap
            }
        }
    }
    Flickable {
        WheelScroll { step: root.lineH * 3 }
        id: flick
        anchors.fill: parent; anchors.leftMargin: gutter.width; anchors.topMargin: 8
        contentWidth: root.wrap ? width : Math.max(width, edit.contentWidth + 24)
        contentHeight: edit.contentHeight + 16
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        C.ScrollBar.vertical: ScrollBarV {}
        C.ScrollBar.horizontal: ScrollBarH {}
        TextEdit {
            id: edit
            x: 10
            width: root.wrap ? flick.width - 20 : Math.max(flick.width - 20, contentWidth)
            readOnly: true
            selectByMouse: true
            persistentSelection: true
            textFormat: TextEdit.PlainText
            wrapMode: root.wrap ? TextEdit.WrapAnywhere : TextEdit.NoWrap
            font: fm.font
            color: Theme.logText
            selectionColor: Theme.alpha(Theme.accent, 0.45)
            selectedTextColor: Theme.text
            Keys.onPressed: (e) => {
                if (e.matches(StandardKey.Copy)) { backend.copyText(selectedText); e.accepted = true }
            }
            MouseArea {                            // right-click menu; left button is left to the text
                anchors.fill: parent
                acceptedButtons: Qt.RightButton
                cursorShape: Qt.IBeamCursor
                onClicked: (m) => menu.popup()
            }
        }
    }
    C.Menu {
        id: menu
        background: Rectangle { implicitWidth: 180; color: Theme.panel; border.color: Theme.lineHi; radius: Theme.radiusSm }
        delegate: C.MenuItem {
            id: mi
            implicitHeight: 32
            contentItem: Text { text: mi.text; color: mi.enabled ? Theme.text : Theme.dim; font.family: Theme.body; font.pixelSize: 13; leftPadding: 4 }
            background: Rectangle { radius: Theme.radiusXs; color: mi.highlighted ? Theme.hoverLayer : "transparent" }
        }
        C.Action { text: "Copy"; enabled: edit.selectedText !== ""; onTriggered: backend.copyText(edit.selectedText) }
        C.Action { text: "Select all"; onTriggered: { edit.forceActiveFocus(); edit.selectAll() } }
        C.Action { text: "Copy all"; onTriggered: backend.copyText(root.text) }
    }
    Text { visible: root.shown === ""; anchors.centerIn: parent; text: "Nothing to show."; color: Theme.muted; font.family: Theme.body; font.pixelSize: 13 }
}
