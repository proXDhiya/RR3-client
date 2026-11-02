import QtQuick

// Desktop scrolling for a Flickable/ListView: the wheel and touchpad scroll in smooth steps, Shift+wheel
// (or a sideways swipe) scrolls horizontally, and dragging with the mouse does not fling the content
// (so it can select text instead). Put it inside the Flickable: WheelScroll {}
WheelHandler {
    id: wh
    property Flickable flick: parent instanceof Flickable ? parent : parent.parent
    property real step: 72                         // pixels per wheel notch
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    Component.onCompleted: if (flick) flick.interactive = false

    function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)) }
    property real targetY: 0
    property real targetX: 0
    property NumberAnimation animY: NumberAnimation { target: wh.flick; property: "contentY"; duration: 140; easing.type: Easing.OutCubic }
    property NumberAnimation animX: NumberAnimation { target: wh.flick; property: "contentX"; duration: 140; easing.type: Easing.OutCubic }

    onWheel: (ev) => {
        const f = flick
        if (!f) return
        let dy = 0, dx = 0
        if (ev.pixelDelta.x !== 0 || ev.pixelDelta.y !== 0) { dy = -ev.pixelDelta.y; dx = -ev.pixelDelta.x }   // touchpad
        else { dy = -ev.angleDelta.y / 120 * step; dx = -ev.angleDelta.x / 120 * step }                      // wheel notches
        if (ev.modifiers & Qt.ShiftModifier) { dx = dx || dy; dy = 0 }
        const maxY = Math.max(0, f.contentHeight - f.height), maxX = Math.max(0, f.contentWidth - f.width)
        if (dy !== 0) {
            const from = animY.running ? targetY : f.contentY
            targetY = clamp(from + dy, 0, maxY)
            if (ev.pixelDelta.y !== 0) { animY.stop(); f.contentY = targetY }
            else { animY.stop(); animY.from = f.contentY; animY.to = targetY; animY.start() }
        }
        if (dx !== 0 && maxX > 0) {
            const fromX = animX.running ? targetX : f.contentX
            targetX = clamp(fromX + dx, 0, maxX)
            if (ev.pixelDelta.x !== 0 || ev.pixelDelta.y !== 0) { animX.stop(); f.contentX = targetX }
            else { animX.stop(); animX.from = f.contentX; animX.to = targetX; animX.start() }
        }
        ev.accepted = true
    }
}
