import QtQuick

// Text input with focus ring. Single line (optionally numbers only) or multi-line.
Rectangle {
    id: root
    property string text
    property string placeholder
    property bool multiline: false
    property bool numeric: false
    property bool negative: false                 // numeric: allow a leading minus
    property string icon
    property string suffix
    property bool invalid: false
    signal accepted()
    signal edited(string text)
    implicitWidth: 260
    implicitHeight: multiline ? 92 : 38
    radius: Theme.radiusSm
    color: Theme.bg2
    border.width: 1
    border.color: invalid ? Theme.red : (single.activeFocus || multi.activeFocus) ? Theme.accent : (hh.hovered ? Theme.lineHi : Theme.line)
    HoverHandler { id: hh; cursorShape: Qt.IBeamCursor }
    Icon { visible: root.icon !== ""; name: root.icon; size: 15; color: Theme.dim; x: 12; anchors.verticalCenter: parent.verticalCenter }

    onTextChanged: { if (single.text !== text) single.text = text; if (multi.text !== text) multi.text = text }
    function focusField() { const f = multiline ? multi : single; f.forceActiveFocus(); f.selectAll() }

    TextInput {
        id: single
        visible: !root.multiline
        anchors.fill: parent
        anchors.leftMargin: root.icon !== "" ? 34 : 12
        anchors.rightMargin: 12 + (suffixText.visible ? suffixText.width + 6 : 0)
        verticalAlignment: TextInput.AlignVCenter
        color: Theme.text; selectionColor: Theme.accent; selectedTextColor: "white"
        font.family: Theme.body; font.pixelSize: 14
        clip: true
        selectByMouse: true
        validator: !root.numeric ? null : root.negative ? signedDigits : digits
        RegularExpressionValidator { id: digits; regularExpression: /[0-9]{0,5}/ }
        RegularExpressionValidator { id: signedDigits; regularExpression: /-?[0-9]{0,5}/ }
        onTextEdited: { root.text = text; root.edited(text) }
        onAccepted: root.accepted()
        Text { visible: !single.text && !single.activeFocus; text: root.placeholder; color: Theme.dim; font: single.font; anchors.verticalCenter: parent.verticalCenter }
    }
    Text { id: suffixText; visible: root.suffix !== "" && !root.multiline; text: root.suffix; color: Theme.dim; font.family: Theme.body; font.pixelSize: 13
           anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter }
    TextEdit {
        id: multi
        visible: root.multiline
        anchors.fill: parent; anchors.margins: 10; anchors.leftMargin: 12
        color: Theme.text; selectionColor: Theme.accent; selectedTextColor: "white"
        font.family: Theme.body; font.pixelSize: 14
        wrapMode: TextEdit.Wrap
        selectByMouse: true
        clip: true
        onTextChanged: if (root.text !== text) { root.text = text; root.edited(text) }
        Text { visible: !multi.text && !multi.activeFocus; text: root.placeholder; color: Theme.dim; font: multi.font }
    }
}
