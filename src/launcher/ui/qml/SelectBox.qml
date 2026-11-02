import QtQuick
import QtQuick.Controls.Basic as C

// Dropdown. model: [{value, label}]. The list opens in the window's top layer (never clipped or covered),
// below the box or above it when there is more room there, and scrolls when long.
Item {
    id: root
    property var model: []
    property var value
    signal picked(var value)
    implicitWidth: 220; implicitHeight: 38
    activeFocusOnTab: true
    Accessible.role: Accessible.ComboBox
    Accessible.name: label
    Keys.onSpacePressed: popup.open()
    Keys.onReturnPressed: popup.open()
    Keys.onDownPressed: popup.open()
    function openList() { popup.open() }
    onVisibleChanged: if (!visible) popup.close()           // e.g. the page was switched while open
    readonly property string label: { for (const m of model) if (m.value === value) return m.label; return "Choose…" }

    Rectangle {
        anchors.fill: parent; radius: Theme.radiusSm
        color: Theme.bg2
        border.color: popup.opened ? Theme.accent : (ma.containsMouse ? Theme.lineHi : Theme.line)
        Text {
            text: root.label; color: Theme.text; font.family: Theme.body; font.pixelSize: 14
            anchors.verticalCenter: parent.verticalCenter; x: 12
            width: parent.width - 44; elide: Text.ElideRight
        }
        Icon { name: "arrow"; size: 14; color: Theme.muted; rotation: popup.opened ? -90 : 90
               anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter }
        MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                    onClicked: popup.opened ? popup.close() : popup.open() }
        FocusRing { target: root }
    }

    C.Popup {
        id: popup
        readonly property int rowH: 34
        readonly property real wanted: root.model.length * rowH + 8
        property bool above: false
        property real room: 300
        width: Math.max(root.width, 180)
        height: Math.min(wanted, room)
        y: above ? -height - 4 : root.height + 4
        padding: 4
        modal: false
        focus: true
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutsideParent
        onAboutToShow: {
            const win = root.Window.window
            const top = root.mapToItem(null, 0, 0).y
            const below = (win ? win.height : 800) - top - root.height - 16
            const over = top - 56                                  // keep clear of the title bar
            above = below < Math.min(wanted, 240) && over > below
            room = Math.max(120, Math.min(360, above ? over : below))
            list.currentIndex = Math.max(0, root.model.findIndex(m => m.value === root.value))
            list.positionViewAtIndex(list.currentIndex, ListView.Contain)
            list.forceActiveFocus()
        }
        background: Rectangle { radius: Theme.radiusSm; color: Theme.panel; border.color: Theme.lineHi }
        contentItem: ListView {
            WheelScroll {}
            id: list
            clip: true
            model: root.model
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: true
            Keys.onReturnPressed: { popup.close(); root.picked(root.model[currentIndex].value); root.forceActiveFocus() }
            Keys.onSpacePressed: { popup.close(); root.picked(root.model[currentIndex].value); root.forceActiveFocus() }
            C.ScrollBar.vertical: ScrollBarV { }
            delegate: Rectangle {
                required property var modelData
                width: list.width; height: popup.rowH; radius: Theme.radiusXs
                required property int index
                color: im.containsMouse || (list.activeFocus && index === list.currentIndex) ? Theme.hoverLayer : "transparent"
                Text { text: modelData.label; x: 10; width: parent.width - 40; elide: Text.ElideRight; anchors.verticalCenter: parent.verticalCenter
                       color: modelData.value === root.value ? Theme.accentText : Theme.text; font.family: Theme.body; font.pixelSize: 13 }
                Icon { visible: modelData.value === root.value; name: "check"; size: 14; color: Theme.accentText
                       anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter }
                MouseArea { id: im; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            onClicked: { popup.close(); root.picked(modelData.value) } }
            }
        }
    }
}
