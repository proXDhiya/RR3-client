import QtQuick

// Line chart on a Canvas: several series, gradient fill, grid, reference lines and a hover readout.
// series: [{label, color, values: [numbers]}], refs: [{value, label, color}]
Rectangle {
    id: root
    property string title
    property string unit
    property var series: []
    property var refs: []
    property real minMax: 1
    property real fixedMax: 0
    property string xLabel
    property bool compact: false
    color: compact ? "transparent" : Theme.card
    radius: Theme.radius
    border.width: compact ? 0 : 1
    border.color: Theme.line
    implicitHeight: compact ? 46 : 220
    property int hoverIndex: -1

    onSeriesChanged: canvas.requestPaint()
    onRefsChanged: canvas.requestPaint()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()
    Connections { target: Theme; function onDarkChanged() { canvas.requestPaint() } }

    function niceMax(v) {
        if (v <= 0) return 1
        const e = Math.pow(10, Math.floor(Math.log10(v)))
        for (const m of [1, 1.2, 1.5, 2, 2.5, 3, 4, 5, 6, 8, 10]) if (v <= m * e) return m * e
        return 10 * e
    }
    readonly property var plot: compact ? Qt.rect(2, 4, width - 4, height - 8) : Qt.rect(48, 44, width - 64, height - 72)
    readonly property int count: { let n = 0; for (const s of series) n = Math.max(n, s.values ? s.values.length : 0); return n }
    readonly property real vmax: {
        if (fixedMax > 0) return fixedMax
        let m = minMax
        for (const s of series) for (const v of (s.values || [])) if (v > m) m = v
        for (const r of refs) if (r.value > m && !compact) m = r.value
        return niceMax(m * 1.08)
    }

    Text {
        visible: !root.compact
        x: 18; y: 14
        text: root.title.toUpperCase()
        color: Theme.muted; font.family: Theme.body; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1.2
    }
    Row {                                       // legend with current values
        visible: !root.compact
        anchors.right: parent.right; anchors.rightMargin: 16; y: 12
        spacing: 14
        Repeater {
            model: root.series
            delegate: Row {
                required property var modelData
                spacing: 6
                Rectangle { width: 9; height: 9; radius: 2; color: modelData.color; anchors.verticalCenter: parent.verticalCenter }
                Text {
                    property var vals: modelData.values || []
                    property real v: root.hoverIndex >= 0 && root.hoverIndex < vals.length ? vals[root.hoverIndex] : (vals.length ? vals[vals.length - 1] : NaN)
                    text: modelData.label + (isNaN(v) ? "" : "  " + (v >= 100 ? v.toFixed(0) : v.toFixed(1)) + root.unit)
                    color: Theme.text; font.family: Theme.mono; font.pixelSize: 12
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }
    }
    Canvas {
        id: canvas
        anchors.fill: parent
        renderStrategy: Canvas.Cooperative
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const p = root.plot, vmax = root.vmax, n = root.count
            const X = (i) => p.x + (n <= 1 ? 0 : p.width * i / (n - 1))
            const Y = (v) => p.y + p.height - p.height * Math.min(v, vmax) / vmax
            if (!root.compact) {
                ctx.font = "11px '" + Theme.mono + "'"
                for (let i = 0; i <= 4; i++) {
                    const y = p.y + p.height - p.height * i / 4
                    ctx.strokeStyle = i === 0 ? String(Theme.gridBase) : String(Theme.grid)
                    ctx.lineWidth = 1
                    ctx.beginPath(); ctx.moveTo(p.x, y + 0.5); ctx.lineTo(p.x + p.width, y + 0.5); ctx.stroke()
                    ctx.fillStyle = String(Theme.dim); ctx.textAlign = "right"
                    const val = vmax * i / 4
                    ctx.fillText(vmax >= 8 ? val.toFixed(0) : val.toFixed(1), p.x - 8, y + 4)
                }
                if (root.xLabel) { ctx.textAlign = "right"; ctx.fillText(root.xLabel, p.x + p.width, p.y + p.height + 18) }
                for (const r of root.refs) {
                    if (r.value > vmax) continue
                    const y = Y(r.value)
                    ctx.strokeStyle = Qt.rgba(Qt.color(r.color).r, Qt.color(r.color).g, Qt.color(r.color).b, 0.55)
                    ctx.setLineDash([4, 4])
                    ctx.beginPath(); ctx.moveTo(p.x, y); ctx.lineTo(p.x + p.width, y); ctx.stroke()
                    ctx.setLineDash([])
                    ctx.fillStyle = r.color; ctx.textAlign = "left"
                    ctx.fillText(r.label, p.x + 6, y - 5)
                }
            }
            if (n < 2) {
                if (!root.compact) { ctx.fillStyle = String(Theme.dim); ctx.textAlign = "center"; ctx.font = "13px '" + Theme.body + "'"
                                     ctx.fillText("Waiting for data", p.x + p.width / 2, p.y + p.height / 2) }
                return
            }
            for (const s of root.series) {
                const vals = s.values || []
                if (vals.length < 2) continue
                const c = Qt.color(s.color)
                const g = ctx.createLinearGradient(0, p.y, 0, p.y + p.height)
                g.addColorStop(0, Qt.rgba(c.r, c.g, c.b, root.compact ? 0.35 : 0.28))
                g.addColorStop(1, Qt.rgba(c.r, c.g, c.b, 0))
                ctx.beginPath()
                ctx.moveTo(X(0), Y(vals[0]))
                for (let i = 1; i < vals.length; i++) ctx.lineTo(X(i), Y(vals[i]))
                ctx.lineTo(X(vals.length - 1), p.y + p.height); ctx.lineTo(X(0), p.y + p.height); ctx.closePath()
                ctx.fillStyle = g; ctx.fill()
                ctx.beginPath()
                ctx.moveTo(X(0), Y(vals[0]))
                for (let i = 1; i < vals.length; i++) ctx.lineTo(X(i), Y(vals[i]))
                ctx.strokeStyle = s.color; ctx.lineWidth = root.compact ? 1.6 : 2; ctx.lineJoin = "round"; ctx.stroke()
            }
            if (root.hoverIndex >= 0 && !root.compact) {
                const x = X(root.hoverIndex)
                ctx.strokeStyle = String(Theme.cursor); ctx.lineWidth = 1
                ctx.beginPath(); ctx.moveTo(x, p.y); ctx.lineTo(x, p.y + p.height); ctx.stroke()
                for (const s of root.series) {
                    const v = (s.values || [])[root.hoverIndex]
                    if (v === undefined) continue
                    ctx.fillStyle = s.color
                    ctx.beginPath(); ctx.arc(x, Y(v), 4, 0, Math.PI * 2); ctx.fill()
                    ctx.strokeStyle = String(Theme.card); ctx.lineWidth = 2; ctx.stroke()
                }
            }
        }
    }
    MouseArea {
        anchors.fill: parent
        hoverEnabled: !root.compact
        onPositionChanged: (m) => {
            const p = root.plot
            if (root.count < 2 || m.x < p.x || m.x > p.x + p.width) { root.hoverIndex = -1 }
            else root.hoverIndex = Math.round((m.x - p.x) / p.width * (root.count - 1))
            canvas.requestPaint()
        }
        onExited: { root.hoverIndex = -1; canvas.requestPaint() }
    }
}
