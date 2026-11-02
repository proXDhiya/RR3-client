import QtQuick
import QtQuick.Controls.Basic as C

// Performance: live metrics while playing, or any recorded session.
Item {
    id: page
    readonly property bool running: !!(backend.state || {}).running
    readonly property var live: backend.live || ({})
    property string source: "live"                 // "live" or a session id
    property var rec: []                            // rows of a recorded session's metrics.csv
    property var hist: ({ fps: [], cpu: [], sys: [], rss: [], heap: [], gpu: [], vram: [], ft: [] })

    Connections {
        target: backend
        function onLiveChanged() {
            const l = backend.live
            if (!l || l.fps === undefined) return
            const h = page.hist, g = l.gpu || {}
            const push = (k, v) => { h[k] = h[k].concat([v]).slice(-600) }
            push("fps", l.fps); push("cpu", (l.cpu || {}).process_pct || 0); push("sys", (l.cpu || {}).system_pct || 0)
            push("rss", (l.memory || {}).rss_mb || 0); push("heap", (l.runtime || {}).guest_heap_mb || 0)
            push("gpu", g.util_pct || 0); push("vram", g.mem_total_mb ? g.mem_used_mb / g.mem_total_mb * 100 : 0)
            push("ft", (l.frame_ms || {}).avg || 0)
            page.hist = h
        }
    }
    function pick(v) {
        source = v
        rec = v === "live" ? [] : backend.sessionMetrics(v)
    }
    readonly property bool showLive: source === "live"
    readonly property real pad: width < 760 ? 20 : 32
    function col(k) { return rec.map(r => +r[k] || 0) }
    function avg(a) { return a.length ? a.reduce((x, y) => x + y, 0) / a.length : 0 }
    function maxOf(a) { return a.length ? Math.max.apply(null, a) : 0 }

    PageHeader {
        id: header
        x: page.pad; y: 28; width: page.width - 2 * page.pad
        bleed: page.pad
        scrolled: scroller.contentY > 2
        title: "Performance"
        subtitle: page.showLive ? (page.running ? "Live from the running game, twice a second." : "Start the game to see live metrics, or pick a recorded session.")
                                : "Recorded session " + page.source
        Item { visible: page.showLive; width: liveChip.width; height: 38
            Chip { id: liveChip; anchors.verticalCenter: parent.verticalCenter; text: page.running ? "LIVE" : "IDLE"; tint: page.running ? Theme.green : Theme.muted; pulse: page.running } }
        SelectBox {
            objectName: "sourceSelect"
            width: 290
            model: [{ value: "live", label: "Live (current game)" }].concat((backend.sessions || []).filter(s => s.hasMetrics).slice(0, 40)
                   .map(s => ({ value: s.id, label: (s.started || s.id) + "  ·  " + Theme.fmtDur(s.duration_s || 0) })))
            value: page.source
            onPicked: (v) => page.pick(v)
        }
        Btn { text: "Export CSV"; icon: "download"; available: !page.showLive || (backend.sessions || []).length > 0
              tip: "Save the per-second metrics as a spreadsheet file"
              onClicked: backend.exportMetrics(page.showLive ? ((backend.live || {}).session || ((backend.sessions || [])[0] || {}).id || "") : page.source) }
    }

    Flickable {
        WheelScroll {}
        id: scroller
        anchors.top: header.bottom; anchors.topMargin: 16
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        contentHeight: col.implicitHeight + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        C.ScrollBar.vertical: ScrollBarV {}
        Column {
            id: col
            x: page.pad; y: 4; width: parent.width - 2 * page.pad
            spacing: 18
            Grid {
                id: kpis
                width: parent.width; columns: width >= 1000 ? 4 : 2; columnSpacing: 14; rowSpacing: 14
                readonly property real cw: (width - (columns - 1) * 14) / columns
                readonly property var fm: page.live.frame_ms || ({})
                readonly property var g: page.live.gpu || ({})
                readonly property var rt: page.live.runtime || ({})
                readonly property var mem: page.live.memory || ({})
                readonly property int cap: (page.live.info || {}).fps_cap || 0
                Kpi { width: kpis.cw; caption: "Frame rate"; unit: "fps"
                      value: page.showLive ? (page.running ? (page.live.fps || 0).toFixed(0) : "") : page.avg(page.col("fps")).toFixed(0)
                      tint: { const f = page.showLive ? (page.live.fps || 0) : page.avg(page.col("fps")); const t = kpis.cap || 60; return !page.running && page.showLive ? Theme.text : f >= t * 0.92 ? Theme.green : f >= t * 0.5 ? Theme.amber : Theme.red }
                      detail: page.showLive ? (page.running ? "avg " + (page.live.fps_avg || 0).toFixed(0) + "  ·  1% low " + (page.live.low1_fps || 0).toFixed(0) + "  ·  cap " + (kpis.cap || "∞") : "Start the game to see it live")
                                            : "min " + Math.min.apply(null, page.col("fps").concat([999])).toFixed(0) + "  ·  max " + page.maxOf(page.col("fps")).toFixed(0)
                      spark: page.showLive ? page.hist.fps.slice(-90) : page.col("fps"); sparkColor: Theme.green }
                Kpi { width: kpis.cw; caption: "Frame time"; unit: "ms"
                      value: page.showLive ? (page.running ? (kpis.fm.avg || 0).toFixed(1) : "") : page.avg(page.col("frame_avg_ms")).toFixed(1)
                      detail: page.showLive ? (page.running ? "p95 " + (kpis.fm.p95 || 0).toFixed(1) + "  ·  p99 " + (kpis.fm.p99 || 0).toFixed(1) + "  ·  max " + (kpis.fm.max || 0).toFixed(0) : "")
                                            : "worst p95 " + page.maxOf(page.col("frame_p95_ms")).toFixed(1) + " ms"
                      spark: page.showLive ? page.hist.ft.slice(-90) : page.col("frame_avg_ms"); sparkColor: Theme.cyan }
                Kpi { width: kpis.cw; caption: "CPU (game)"; unit: "%"
                      value: page.showLive ? (page.running ? ((page.live.cpu || {}).process_pct || 0).toFixed(0) : "") : page.avg(page.col("cpu_pct")).toFixed(0)
                      detail: page.showLive ? (page.running ? "system " + ((page.live.cpu || {}).system_pct || 0).toFixed(0) + "% of " + ((page.live.cpu || {}).cores || 0) + " threads" : "") : "peak " + page.maxOf(page.col("cpu_pct")).toFixed(0) + "%"
                      spark: page.showLive ? page.hist.cpu.slice(-90) : page.col("cpu_pct"); sparkColor: Theme.accent2 }
                Kpi { width: kpis.cw; caption: "Memory"; unit: "MB"
                      value: page.showLive ? (page.running ? (kpis.mem.rss_mb || 0).toFixed(0) : "") : page.maxOf(page.col("rss_mb")).toFixed(0)
                      detail: page.showLive ? (page.running ? "peak " + (kpis.mem.peak_rss_mb || 0).toFixed(0) + "  ·  game heap " + (kpis.rt.guest_heap_mb || 0).toFixed(0) + " MB" : "") : "peak resident memory"
                      spark: page.showLive ? page.hist.rss.slice(-90) : page.col("rss_mb"); sparkColor: Theme.violet }
                Kpi { width: kpis.cw; caption: "GPU load"; unit: "%"
                      value: page.showLive ? (page.running && kpis.g.util_pct !== undefined ? String(kpis.g.util_pct) : "") : page.avg(page.col("gpu_pct")).toFixed(0)
                      detail: page.showLive ? (page.running ? (kpis.g.temp_c || "n/a") + "°C  ·  " + (kpis.g.clock_mhz || "n/a") + " MHz  ·  " + (kpis.g.power_w || 0).toFixed(0) + " W" : "") : "max temp " + page.maxOf(page.col("gpu_temp_c")).toFixed(0) + "°C"
                      spark: page.showLive ? page.hist.gpu.slice(-90) : page.col("gpu_pct"); sparkColor: Theme.green }
                Kpi { width: kpis.cw; caption: "GPU memory"; unit: "MB"
                      value: page.showLive ? (page.running ? (kpis.g.mem_used_mb || 0).toFixed(0) : "") : page.maxOf(page.col("gpu_mem_mb")).toFixed(0)
                      detail: page.showLive ? (page.running ? "game " + (kpis.g.process_mem_mb || 0).toFixed(0) + " MB  ·  of " + (kpis.g.mem_total_mb || 0).toFixed(0) : "") : "peak, whole GPU" }
                Kpi { width: kpis.cw; caption: "Draw calls / frame"
                      value: page.showLive ? (page.running ? (kpis.rt.draw_calls_per_frame || 0).toFixed(0) : "") : page.avg(page.col("draw_calls")).toFixed(0)
                      detail: page.showLive ? (page.running ? (kpis.rt.guest_threads || 0) + " game threads" : "") : "average" }
                Kpi { width: kpis.cw; caption: "Log"
                      value: page.showLive ? (page.running ? String((page.live.log || {}).errors || 0) : "") : String(page.maxOf(page.col("errors")))
                      unit: "errors"
                      tint: (page.showLive ? ((page.live.log || {}).errors || 0) : page.maxOf(page.col("errors"))) > 0 ? Theme.red : Theme.text
                      detail: page.showLive ? (page.running ? ((page.live.log || {}).warnings || 0) + " warnings" : "") : "" }
            }

            LineChart {
                width: parent.width; height: 250
                title: page.showLive ? "Frame times · last 240 frames" : "Frame times · per second"
                unit: " ms"; minMax: 20
                series: page.showLive ? [{ label: "frame", color: Theme.cyan, values: page.live.frame_times || [] }]
                                      : [{ label: "avg", color: Theme.cyan, values: page.col("frame_avg_ms") }, { label: "p95", color: Theme.amber, values: page.col("frame_p95_ms") }]
                refs: { const c = (page.live.info || {}).fps_cap; const r = [{ value: 16.7, label: "60 fps", color: Theme.green }, { value: 33.3, label: "30 fps", color: Theme.amber }]
                        if (page.showLive && c) r.unshift({ value: 1000 / c, label: "cap " + c, color: Theme.accentText }); return r }
            }

            Card {
                id: budget
                width: parent.width; height: budgetCol.implicitHeight + 40
                readonly property var b: page.showLive ? (page.live.breakdown_ms || {}) : ({ game: page.avg(page.col("game_ms")), swap: page.avg(page.col("swap_ms")), java: 0, idle: 0 })
                readonly property var parts: [{ l: "Game logic + rendering", v: b.game || 0, c: Theme.accent }, { l: "Presenting", v: b.swap || 0, c: Theme.violet },
                                              { l: "Android side", v: b.java || 0, c: Theme.amber }, { l: "Waiting for the cap", v: b.idle || 0, c: Theme.track }]
                readonly property real total: Math.max(0.001, parts.reduce((a, p) => a + p.v, 0))
                Column {
                    id: budgetCol
                    width: parent.width; spacing: 14
                    CardHead { icon: "gauge"; title: "Where the frame time goes" }
                    Rectangle {
                        id: bar
                        width: parent.width; height: 12; radius: Theme.radiusXs; color: Theme.bg2; clip: true
                        Row {
                            Repeater {
                                model: budget.parts
                                Rectangle { required property var modelData; height: 12; color: modelData.c
                                            width: bar.width * modelData.v / budget.total
                                            Behavior on width { NumberAnimation { duration: 400; easing.type: Easing.OutCubic } } }
                            }
                        }
                    }
                    Flow {
                        width: parent.width
                        spacing: 22
                        Repeater {
                            model: budget.parts
                            Row { required property var modelData; spacing: 7
                                Rectangle { width: 9; height: 9; radius: 2; color: modelData.c; anchors.verticalCenter: parent.verticalCenter }
                                Text { text: modelData.l + "  " + modelData.v.toFixed(1) + " ms"; color: Theme.text; font.family: Theme.body; font.pixelSize: 13 } }
                        }
                    }
                }
            }

            Grid {
                width: parent.width; columns: width >= 900 ? 2 : 1; columnSpacing: 14; rowSpacing: 14
                readonly property real cw: (width - (columns - 1) * 14) / columns
                readonly property string xl: page.showLive ? "last 5 min" : Theme.fmtDur(page.rec.length) + " recorded"
                LineChart { width: parent.cw; height: 210; title: "Frame rate"; minMax: 60; xLabel: parent.xl
                            series: [{ label: "fps", color: Theme.green, values: page.showLive ? page.hist.fps : page.col("fps") }] }
                LineChart { width: parent.cw; height: 210; title: "CPU"; unit: "%"; minMax: 100; xLabel: parent.xl
                            series: page.showLive ? [{ label: "game", color: Theme.accent2, values: page.hist.cpu }, { label: "system", color: Theme.violet, values: page.hist.sys }]
                                                  : [{ label: "game", color: Theme.accent2, values: page.col("cpu_pct") }] }
                LineChart { width: parent.cw; height: 210; title: "Memory"; unit: " MB"; minMax: 512; xLabel: parent.xl
                            series: page.showLive ? [{ label: "resident", color: Theme.violet, values: page.hist.rss }, { label: "game heap", color: Theme.cyan, values: page.hist.heap }]
                                                  : [{ label: "resident", color: Theme.violet, values: page.col("rss_mb") }] }
                LineChart { width: parent.cw; height: 210; title: "GPU"; unit: "%"; fixedMax: 100; xLabel: parent.xl
                            series: page.showLive ? [{ label: "load", color: Theme.green, values: page.hist.gpu }, { label: "memory", color: Theme.cyan, values: page.hist.vram }]
                                                  : [{ label: "load", color: Theme.green, values: page.col("gpu_pct") }] }
            }

            Card {
                width: parent.width
                visible: page.showLive && page.running
                height: Math.min(14, ((page.live.cpu || {}).threads || []).length) * 30 + 70
                Column {
                    id: threadsCol
                    anchors.fill: parent; spacing: 10
                    CardHead { icon: "cpu"; title: "Threads  ·  100% = one CPU core" }
                    Repeater {
                        model: ((page.live.cpu || {}).threads || []).slice(0, 14)
                        delegate: Row {
                            required property var modelData
                            spacing: 12
                            Text { text: modelData.name; width: Math.min(180, threadsCol.width * 0.3); color: Theme.text; font.family: Theme.mono; font.pixelSize: 12; elide: Text.ElideRight }
                            Rectangle { width: Math.max(80, threadsCol.width - Math.min(180, threadsCol.width * 0.3) - 96); height: 8; radius: 4; color: Theme.bg2; anchors.verticalCenter: parent.verticalCenter
                                Rectangle { height: 8; radius: 4; width: parent.width * Math.min(1, modelData.pct / 100)
                                            color: modelData.pct > 85 ? Theme.accent : modelData.pct > 40 ? Theme.amber : Theme.cyan
                                            Behavior on width { NumberAnimation { duration: 400 } } } }
                            Text { text: modelData.pct.toFixed(1) + "%"; width: 60; horizontalAlignment: Text.AlignRight; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 12 }
                        }
                    }
                }
            }
        }
    }
}
