import QtQuick
import QtQuick.Controls.Basic as C

// Logs: every play session, grouped by day, on the left; the selected session on the right: its facts,
// then its game log, errors, console output, network requests and details in an editor-like viewer.
Item {
    id: page
    readonly property var list: backend.sessions || []
    property string sid: ""
    property string tab: "game"
    property int level: 0                           // 0 all, 2 warnings and errors, 3 errors only
    property string query: ""
    property bool follow: true
    property bool showDate: false
    property bool wrap: false
    property var log: ({})
    readonly property var cur: { for (const s of list) if (s.id === sid) return s; return null }
    readonly property bool compact: width < 860
    readonly property bool running: !!cur && cur.status === "running"

    onListChanged: if (!cur && list.length) sid = list[0].id
    onSidChanged: reload()
    onTabChanged: reload()
    function reload() { log = sid ? backend.sessionLog(sid, tab) : ({}) }
    Timer { interval: 1500; repeat: true; running: page.visible && page.running; onTriggered: page.reload() }

    // ------------------------------------------------------------------ text shown in the viewer
    function lineLevel(l) {
        const u = l.slice(0, 90)
        if (/ (ERROR|CRITICAL|FATAL) |Traceback/.test(u)) return 3
        if (/ WARN(ING)? /.test(u)) return 2
        return 1
    }
    readonly property var filtered: {
        const src = log.lines || []
        const q = query.toLowerCase()
        if (!level && !q) return src
        return src.filter(l => (!level || lineLevel(l) >= level) && (!q || l.toLowerCase().includes(q)))
    }
    readonly property var netRows: { const q = query.toLowerCase(); return (log.rows || []).filter(r => !q || (r.url + " " + r.method + " " + r.status).toLowerCase().includes(q)) }
    readonly property string viewText: {
        if (tab === "details") return log.text || ""
        if (tab === "network")
            return netRows.map(r => new Date(r.t * 1000).toTimeString().slice(0, 8) + "  " + (r.status + "    ").slice(0, 4) + " "
                                    + (r.method + "      ").slice(0, 6) + " " + r.url + (r.bytes ? "   (" + r.bytes + " bytes)" : "")).join("\n")
        const lines = showDate ? filtered : filtered.map(l => l.replace(/^\d{4}-\d\d-\d\d /, ""))
        return lines.join("\n")
    }
    readonly property int shownCount: tab === "network" ? netRows.length : tab === "details" ? 0 : filtered.length
    readonly property int totalCount: tab === "network" ? (log.rows || []).length : (log.lines || []).length

    function dayLabel(stamp) {
        if (!stamp) return ""
        const d = new Date(stamp.replace(" ", "T")), now = new Date(Theme.now)
        const day = (x) => new Date(x.getFullYear(), x.getMonth(), x.getDate()).getTime()
        const diff = Math.round((day(now) - day(d)) / 86400000)
        return diff === 0 ? "Today" : diff === 1 ? "Yesterday" : d.toLocaleDateString(Theme.locale, "dddd d MMMM")
    }
    function span(s) { return (s.started || "").slice(11, 16) + (s.ended ? " to " + s.ended.slice(11, 16) : "") }

    // ------------------------------------------------------------------ sessions
    Rectangle {
        id: side
        visible: !page.compact
        width: page.compact ? 0 : page.width < 1100 ? 270 : 310; height: parent.height
        color: Theme.bg
        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.line }
        Item {
            id: sideHead
            x: Theme.s6; y: 28; width: parent.width - 2 * Theme.s6; height: 56
            Column { spacing: 4
                Text { text: "Logs"; color: Theme.text; font.family: Theme.display; font.pixelSize: 28; font.weight: Font.Bold }
                Text { text: page.list.length + (page.list.length === 1 ? " session" : " sessions"); color: Theme.muted; font.family: Theme.body; font.pixelSize: 14 } }
            Row { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                IconBtn { icon: "folder"; tip: "Open the logs folder"; onClicked: backend.openFolder("logs", "") }
                IconBtn { icon: "broom"; tip: "Delete old sessions"; onClicked: pruneDlg.open() } }
        }
        ListView {
            id: sessionList
            anchors.top: sideHead.bottom; anchors.topMargin: Theme.s4; anchors.bottom: parent.bottom
            width: parent.width
            clip: true; spacing: 2
            boundsBehavior: Flickable.StopAtBounds
            C.ScrollBar.vertical: ScrollBarV {}
            WheelScroll {}
            model: page.list
            delegate: Column {
                id: entry
                required property var modelData
                required property int index
                readonly property bool on: modelData.id === page.sid
                readonly property bool newDay: index === 0 || page.dayLabel(page.list[index - 1].started) !== page.dayLabel(modelData.started)
                width: sessionList.width
                Text {
                    visible: entry.newDay
                    x: Theme.s6; topPadding: entry.index === 0 ? 0 : Theme.s4; bottomPadding: Theme.s2
                    text: page.dayLabel(entry.modelData.started).toUpperCase()
                    color: Theme.muted; font.family: Theme.body; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1
                }
                Rectangle {
                    x: Theme.s3; width: sessionList.width - 2 * Theme.s3 - 8; height: 62; radius: Theme.radiusSm
                    color: entry.on ? Theme.cardHi : sh.hovered ? Theme.hoverLayer : "transparent"
                    Rectangle { visible: entry.on; width: 3; height: 28; radius: 2; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                    Column {
                        x: Theme.s4; anchors.verticalCenter: parent.verticalCenter; spacing: 4; width: parent.width - 2 * Theme.s4
                        Item {
                            width: parent.width; height: 20
                            Row { spacing: Theme.s2; anchors.verticalCenter: parent.verticalCenter
                                Rectangle { width: 8; height: 8; radius: 4; color: Theme.statusColor(entry.modelData.status); anchors.verticalCenter: parent.verticalCenter }
                                Text { text: page.span(entry.modelData); color: Theme.text; font.family: Theme.body; font.pixelSize: 14; font.weight: Font.DemiBold } }
                            Rectangle {
                                visible: (entry.modelData.errors || 0) > 0
                                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                                width: errText.implicitWidth + 12; height: 18; radius: Theme.radiusXs; color: Theme.alpha(Theme.red, 0.14)
                                Text { id: errText; anchors.centerIn: parent; text: entry.modelData.errors + (entry.modelData.errors === 1 ? " error" : " errors")
                                       color: Theme.red; font.family: Theme.body; font.pixelSize: 11; font.weight: Font.DemiBold }
                            }
                        }
                        Text {
                            width: parent.width; elide: Text.ElideRight
                            text: (entry.modelData.status === "running" ? "Running" : entry.modelData.duration_s ? Theme.fmtDur(entry.modelData.duration_s) : (entry.modelData.status || ""))
                                  + (entry.modelData.save_slot ? "  ·  " + entry.modelData.save_slot : "")
                            color: Theme.muted; font.family: Theme.body; font.pixelSize: 12
                        }
                    }
                    HoverHandler { id: sh; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: page.sid = entry.modelData.id }
                }
            }
            Text { visible: sessionList.count === 0; x: Theme.s6; text: "No sessions yet."; color: Theme.muted; font.family: Theme.body; font.pixelSize: 13 }
        }
    }

    // ------------------------------------------------------------------ the selected session
    Item {
        id: viewer
        anchors.left: page.compact ? parent.left : side.right; anchors.right: parent.right
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.leftMargin: page.compact ? 20 : Theme.s6; anchors.rightMargin: page.compact ? 20 : Theme.s6; anchors.bottomMargin: Theme.s6
        visible: !!page.cur
        readonly property bool tight: width < 720

        Column {
            id: top
            y: 28; width: parent.width
            spacing: Theme.s4

            Item {                                       // narrow: sessions as a dropdown
                visible: page.compact
                width: parent.width; height: 40
                Text { text: "Logs"; color: Theme.text; font.family: Theme.display; font.pixelSize: 24; font.weight: Font.Bold; anchors.verticalCenter: parent.verticalCenter }
                SelectBox {
                    anchors.right: prune2.left; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(340, parent.width - 140)
                    model: page.list.map(s => ({ value: s.id, label: page.dayLabel(s.started) + "  ·  " + page.span(s) }))
                    value: page.sid
                    onPicked: (v) => page.sid = v
                }
                IconBtn { id: prune2; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "broom"; tip: "Delete old sessions"; onClicked: pruneDlg.open() }
            }

            Item {                                       // title and actions
                width: parent.width; height: 34
                Row {
                    spacing: Theme.s3; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - actions.width - Theme.s4; clip: true
                    Text { text: page.cur ? page.dayLabel(page.cur.started) + "  ·  " + page.span(page.cur) : ""
                           color: Theme.text; font.family: Theme.display; font.pixelSize: viewer.tight ? 18 : 21; font.weight: Font.Bold }
                    Chip { text: page.cur ? (page.cur.status || "").toUpperCase() : ""; tint: Theme.statusColor(page.cur ? page.cur.status : "")
                           pulse: page.running; anchors.verticalCenter: parent.verticalCenter }
                }
                Row {
                    id: actions
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: Theme.s1
                    IconBtn { icon: "download"; tip: "Export report (.zip of this session)"; onClicked: backend.exportSession(page.sid) }
                    IconBtn { icon: "folder"; tip: "Open this session's folder"; onClicked: backend.openFolder("session", page.sid) }
                    IconBtn { icon: "trash"; danger: true; available: !page.running
                              tip: page.running ? "This session is still running" : "Delete this session"; onClicked: delDlg.open() }
                }
            }

            Flow {                                       // facts
                width: parent.width; spacing: Theme.s2
                Repeater {
                    model: !page.cur ? [] : [
                        { k: "Duration", v: page.cur.duration_s ? Theme.fmtDur(page.cur.duration_s) : page.running ? "running" : "not recorded" },
                        { k: "Average", v: (page.cur.stats || {}).fps_avg ? page.cur.stats.fps_avg + " fps" : "not recorded" },
                        { k: "Career", v: page.cur.save_slot || "none" },
                        { k: "Errors", v: String(page.cur.errors || 0), bad: (page.cur.errors || 0) > 0 },
                        { k: "Warnings", v: String(page.cur.warnings || 0) },
                        { k: "Exit", v: page.cur.exit_code === undefined ? "running" : String(page.cur.exit_code) + (page.cur.signal ? " (" + page.cur.signal + ")" : "") }]
                    delegate: Rectangle {
                        required property var modelData
                        height: 28; radius: Theme.radiusXs; color: Theme.bg2; border.color: Theme.line
                        width: factRow.implicitWidth + 20
                        Row { id: factRow; anchors.centerIn: parent; spacing: 6
                            Text { text: modelData.k; color: Theme.muted; font.family: Theme.body; font.pixelSize: 12 }
                            Text { text: modelData.v; color: modelData.bad ? Theme.red : Theme.text; font.family: Theme.body; font.pixelSize: 12; font.weight: Font.DemiBold } }
                    }
                }
            }

            Item {                                       // tabs + view options
                width: parent.width; height: 36
                Segmented {
                    small: viewer.width < 640
                    anchors.verticalCenter: parent.verticalCenter
                    model: [{ value: "game", label: viewer.tight ? "Game" : "Game log" },
                            { value: "errors", label: "Errors" + (page.cur && page.cur.errors ? " · " + page.cur.errors : "") },
                            { value: "console", label: "Console" }, { value: "network", label: "Network" },
                            { value: "details", label: viewer.tight ? "Info" : "Details" }]
                    value: page.tab; onPicked: (v) => page.tab = v
                }
                Row {
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: Theme.s1
                    IconBtn { icon: "clock"; tip: page.showDate ? "Hide the date on each line" : "Show the date on each line"; active: page.showDate
                              visible: page.tab !== "network" && page.tab !== "details"; onClicked: page.showDate = !page.showDate }
                    IconBtn { icon: "logs"; tip: page.wrap ? "Do not wrap long lines" : "Wrap long lines"; active: page.wrap; onClicked: page.wrap = !page.wrap }
                    IconBtn { icon: "copy"; tip: "Copy what is shown"
                              onClicked: { backend.copyText(page.viewText); win.toast("ok", "Copied to the clipboard.") } }
                    IconBtn { icon: "follow"; tip: page.follow ? "Following the newest lines (click to stop)" : "Follow the newest lines"
                              active: page.follow; onClicked: { page.follow = !page.follow; if (page.follow) viewerBox.toEnd() } }
                }
            }

            Item {                                       // filter + search
                visible: page.tab !== "details"
                width: parent.width; height: 36
                Segmented {
                    id: levels
                    small: true
                    visible: page.tab !== "network"
                    anchors.verticalCenter: parent.verticalCenter
                    model: [{ value: 0, label: "All" }, { value: 2, label: "Warnings + errors" }, { value: 3, label: "Errors" }]
                    value: page.level; onPicked: (v) => page.level = v
                }
                Field {
                    x: levels.visible ? levels.width + Theme.s3 : 0
                    width: parent.width - x - countText.width - Theme.s3
                    height: 34; icon: "search"
                    placeholder: page.tab === "network" ? "Filter by address" : "Search the log"
                    onEdited: (t) => page.query = t
                }
                Text {
                    id: countText
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    text: page.shownCount === page.totalCount ? page.totalCount + " lines" : page.shownCount + " of " + page.totalCount
                    color: Theme.muted; font.family: Theme.body; font.pixelSize: 12
                }
            }
        }

        TextViewer {
            id: viewerBox
            anchors.top: top.bottom; anchors.topMargin: Theme.s3; anchors.bottom: parent.bottom
            width: parent.width
            wrap: page.wrap
            mode: page.tab === "network" ? "net" : page.tab === "details" ? "json" : page.tab === "console" ? "console" : "log"
            term: page.tab === "details" ? "" : page.query
            followEnd: page.follow && page.tab !== "details"
            text: page.viewText
        }
    }

    Column {                                            // nothing recorded yet
        visible: !page.cur
        anchors.centerIn: parent; anchors.horizontalCenterOffset: side.width / 2
        spacing: 12
        Icon { name: "logs"; size: 52; stroke: 1.2; color: Theme.dim; anchors.horizontalCenter: parent.horizontalCenter }
        Text { text: "No sessions yet"; color: Theme.text; font.family: Theme.display; font.pixelSize: 22; font.weight: Font.Bold; anchors.horizontalCenter: parent.horizontalCenter }
        Text { text: "Every time you play, its log, errors, network requests and performance are kept here."; color: Theme.muted; font.family: Theme.body; font.pixelSize: 14
               anchors.horizontalCenter: parent.horizontalCenter; width: Math.min(implicitWidth, page.width - side.width - 48); wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter }
    }

    ModalDialog { id: delDlg; title: "Delete this session?"; message: "Its logs, network requests and performance data are removed for good."; confirmText: "Delete"; confirmKind: "danger"
                  onConfirmed: { backend.deleteSession(page.sid); page.sid = "" } }
    ModalDialog { id: pruneDlg; title: "Delete old sessions?"; message: "Keeps your 5 newest sessions and deletes the rest."; confirmText: "Delete old"; confirmKind: "danger"
                  onConfirmed: backend.pruneSessions(5) }
}
