import QtQuick
import QtQuick.Controls.Basic as C

// Events: the game's timed championships with their dates (as the game's clock sees them). Any round can
// run again or be planned for a date; the game's own files stay as they are (rr3/events.py).
Item {
    id: page
    objectName: "eventsPage"
    readonly property real pad: width < 760 ? 20 : 32
    property var ev: ({ seasons: [], now: 0, changed: 0 })
    property string editing: ""                     // id of the round being scheduled
    property string tab: "rounds"                   // rounds | special | trials
    property string season: ""                      // the championship year shown ("" is the newest)
    property string filter: "all"                   // all | running | changed
    property string search: ""
    readonly property var seasonNow: { for (const s of ev.seasons) if (s.year === season) return s; return ev.seasons.length ? ev.seasons[0] : null }
    function titleOf(r) { return tab === "rounds" ? roundTitle(r) : r.title }
    // the rows of the tab, after the filter and the search
    readonly property var rows: {
        let list = tab === "rounds" ? (seasonNow ? seasonNow.rounds : []) : tab === "special" ? (ev.special || []) : (ev.timetrial || [])
        if (filter === "running") list = list.filter((r) => r.status === "active" || r.status === "upcoming")
        else if (filter === "changed") list = list.filter((r) => r.changed)
        const q = search.trim().toLowerCase()
        if (q !== "") list = list.filter((r) => page.titleOf(r).toLowerCase().indexOf(q) >= 0)
        return list
    }
    onTabChanged: { editing = ""; search = "" }

    function reload() { ev = backend.eventsList() }
    Component.onCompleted: reload()
    onVisibleChanged: if (visible) reload()
    Connections { target: backend; function onStateChanged() { if (page.visible) page.reload() } }

    function seasonTitle(s) {
        const n = parseInt(s.year) - 2020
        return n >= 1 ? "Season " + n + " Championship" : s.year + " Championship"
    }
    function roundTitle(r) { const m = r.id.match(/ROOKIE_(\d+)$/); return m ? "Rookie round " + parseInt(m[1]) : "Round " + parseInt(r.id.match(/(\d+)$/)[1]) }
    function fmt(ms) { return new Date(ms).toLocaleDateString(Theme.locale, "d MMM yyyy") }
    function timeLeft(ms) {
        const d = (ms - ev.now) / 1000
        if (d <= 0) return ""
        const days = Math.floor(d / 86400), h = Math.floor(d % 86400 / 3600)
        return days > 0 ? days + " d " + h + " h left" : h + " h left"
    }
    function roundLabel(id) {
        const m = id.match(/^(\d{4})_ROUND_(\d+)$/)
        return m ? "Season " + (parseInt(m[1]) - 2020) + " round " + parseInt(m[2]) : ""
    }
    function tint(st) { return st === "active" ? Theme.green : st === "upcoming" ? Theme.accentText : Theme.muted }

    component EventRow: Item {
        id: row
        required property var modelData
        property string kind: "round"                  // "round" or "series"
        property int defaultDays: 14
        readonly property bool open: page.editing === modelData.id
        width: ListView.view ? ListView.view.width - 12 : parent.width
        height: open ? 66 + ed.implicitHeight : 56
        Rectangle { anchors.fill: parent; radius: Theme.radiusSm; color: row.open ? Theme.bg2 : "transparent"; border.color: row.open ? Theme.line : "transparent" }
        Item {
            x: 12; width: parent.width - 24; height: 56
            Column {
                anchors.verticalCenter: parent.verticalCenter; spacing: 3
                width: parent.width - actions.width - 16
                Row { spacing: 10
                    Text { width: Math.min(implicitWidth, parent.parent.width - 200); elide: Text.ElideRight; text: row.kind === "round" ? page.roundTitle(row.modelData) : row.modelData.title + (row.modelData.round ? "  ·  " + page.roundLabel(row.modelData.round) : ""); color: Theme.text; font.family: Theme.body; font.pixelSize: 15; font.weight: Font.DemiBold }
                    Chip { text: row.modelData.status.toUpperCase(); tint: page.tint(row.modelData.status); anchors.verticalCenter: parent.verticalCenter
                           pulse: row.modelData.status === "active" }
                    Chip { visible: row.modelData.changed; text: "RESCHEDULED"; tint: Theme.amber; anchors.verticalCenter: parent.verticalCenter } }
                Text { width: parent.width; elide: Text.ElideRight
                       text: page.fmt(row.modelData.start) + "  to  " + page.fmt(row.modelData.end)
                             + (row.modelData.status === "active" ? "  ·  " + page.timeLeft(row.modelData.end)
                                : row.modelData.status === "upcoming" ? "  ·  starts in " + page.timeLeft(row.modelData.start).replace(" left", "") : "")
                       color: Theme.muted; font.family: Theme.body; font.pixelSize: 12 }
            }
            Row {
                id: actions
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: 6
                Btn { visible: row.modelData.changed && !row.open; text: "Original dates"; small: true; kind: "ghost"
                      tip: "From " + page.fmt(row.modelData.originalStart) + ", " + row.modelData.originalDays + " days"
                      onClicked: { backend.resetRound(row.modelData.id); page.reload() } }
                Btn { visible: !row.open
                      text: row.modelData.status === "active" ? "Change" : "Run again"; icon: "play"; small: true
                      onClicked: { page.editing = row.modelData.id; ed.reset() } }
            }
        }
        Column {
            id: ed
            visible: row.open
            x: 12; y: 60; width: parent.width - 24; spacing: 12
            property string when: "now"
            function reset() { when = "now"; dateField.text = new Date(page.ev.now).toISOString().slice(0, 10); daysField.text = String(row.defaultDays) }
            readonly property bool dateOk: /^\d{4}-\d\d-\d\d$/.test(dateField.text) && !isNaN(Date.parse(dateField.text))
            readonly property int days: Math.max(1, Math.min(365, parseInt(daysField.text) || 0))
            Flow {
                width: parent.width; spacing: 10
                Segmented { model: [{ value: "now", label: "Start now" }, { value: "date", label: "On a date" }]
                            value: ed.when; onPicked: (v) => ed.when = v; small: true }
                Field { id: dateField; visible: ed.when === "date"; width: 150; height: 34; icon: "clock"; placeholder: "2026-12-24"; invalid: !ed.dateOk }
                Field { id: daysField; width: 120; height: 34; numeric: true; suffix: "days" }
            }
            Row {
                spacing: 10
                Btn { text: "Schedule"; kind: "primary"; small: true; available: ed.when === "now" || ed.dateOk
                      onClicked: {
                          const start = ed.when === "now" ? page.ev.now - 60000 : Date.parse(dateField.text + "T00:00:00")
                          if (row.kind === "round" ? backend.scheduleRound(row.modelData.id, start, ed.days) : backend.scheduleSeries(row.modelData.id, start, ed.days)) { page.editing = ""; page.reload() }
                      } }
                Btn { text: "Cancel"; kind: "ghost"; small: true; onClicked: page.editing = "" }
                Text { anchors.verticalCenter: parent.verticalCenter
                       text: "Runs " + ed.days + (ed.days === 1 ? " day" : " days") + ", until " + page.fmt((ed.when === "now" ? page.ev.now : Date.parse(dateField.text + "T00:00:00")) + ed.days * 86400000)
                       visible: ed.when === "now" || ed.dateOk
                       color: Theme.muted; font.family: Theme.body; font.pixelSize: 12 }
            }
        }
    }

    PageHeader {
        id: header
        x: page.pad; y: 28; width: page.width - 2 * page.pad
        bleed: page.pad
        scrolled: false
        title: "Events"; subtitle: "Run championship rounds, special events and time trials of any year again, or plan them for later. Applied the next time the game starts."
        Btn { visible: page.ev.changed > 0; text: "Restore all dates"; icon: "refresh"; kind: "ghost"
              tip: "Every event back to the dates in the game's data"; onClicked: { backend.resetRound(""); page.reload() } }
    }

    // ---------------------------------------------------------------- what to show
    Flow {
        id: bar
        x: page.pad; width: page.width - 2 * page.pad
        anchors.top: header.bottom; anchors.topMargin: 14
        spacing: 10
        Segmented {
            objectName: "eventsTabs"
            model: [{ value: "rounds", label: "Championships" },
                    { value: "special", label: "Special events  " + (page.ev.special || []).length },
                    { value: "trials", label: "Time trials  " + (page.ev.timetrial || []).length }]
            value: page.tab; onPicked: (v) => page.tab = v
        }
        SelectBox {
            visible: page.tab === "rounds" && page.ev.seasons.length > 0
            width: 250; height: 36
            model: page.ev.seasons.map((s) => ({ value: s.year, label: page.seasonTitle(s) + (s.active ? "  (running)" : "") }))
            value: page.seasonNow ? page.seasonNow.year : ""; onPicked: (v) => page.season = v
        }
        Segmented {
            model: [{ value: "all", label: "All" }, { value: "running", label: "Running or coming" }, { value: "changed", label: "Rescheduled" }]
            value: page.filter; onPicked: (v) => page.filter = v
        }
        Field {
            visible: page.tab !== "rounds"
            width: 220; height: 36; icon: "search"; placeholder: "Search by name"
            text: page.search; onEdited: (t) => page.search = t
        }
    }

    Rectangle {                                         // the list: only the rows on screen exist
        id: listBox
        x: page.pad; width: page.width - 2 * page.pad
        anchors.top: bar.bottom; anchors.topMargin: 14
        anchors.bottom: note.top; anchors.bottomMargin: 12
        radius: Theme.radius; color: Theme.panel; border.color: Theme.line
        Text {
            visible: page.rows.length === 0
            anchors.centerIn: parent; width: parent.width - 60; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
            text: page.ev.error ? "The events need the game data. Import it from Settings, Game files."
                  : page.ev.seasons.length === 0 ? "No events found."
                  : page.search !== "" ? "Nothing with that name." : "Nothing here with this filter."
            color: Theme.muted; font.family: Theme.body; font.pixelSize: 14
        }
        ListView {
            id: scroller
            objectName: "eventsScroll"
            anchors.fill: parent; anchors.margins: 8
            clip: true; boundsBehavior: Flickable.StopAtBounds
            spacing: 2
            model: page.rows
            C.ScrollBar.vertical: ScrollBarV {}
            delegate: EventRow { kind: page.tab === "rounds" ? "round" : "series"; defaultDays: page.tab === "rounds" ? 14 : 7 }
        }
    }

    Text {
        id: note
        x: page.pad; width: page.width - 2 * page.pad
        anchors.bottom: parent.bottom; anchors.bottomMargin: 14
        wrapMode: Text.WordWrap
        text: page.rows.length + (page.rows.length === 1 ? " event shown." : " events shown.") + "  Dates follow the game clock (Server page). Progress you made in a round stays when it runs again. Later rounds that were never released are not in the game's data and cannot be added."
        color: Theme.dim; font.family: Theme.body; font.pixelSize: 12
    }
}
