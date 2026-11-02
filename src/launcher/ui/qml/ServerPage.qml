import QtQuick
import QtQuick.Controls.Basic as C

// Server: what answers the game in place of EA's closed servers (etc/server.json). Edits a draft; the save
// bar appears when it differs from what is saved. Features that need a hosted server are shown, greyed out.
Item {
    id: page
    objectName: "serverPage"
    readonly property var st: backend.state || ({})
    property var draft: ({ time: {}, rewards: {} })
    property string savedJson: ""
    readonly property bool dirty: savedJson !== "" && JSON.stringify(draft) !== savedJson
    readonly property real pad: width < 760 ? 20 : 32
    readonly property var preview: { Theme.now; return backend.serverPreview(draft) }   // re-read every 20 s
    readonly property var mp: draft.multiplayer || ({})
    readonly property int mpPlayers: { let n = 0; for (const r of ((preview.mp || {}).rooms || [])) n += r.players.length; return n }
    readonly property bool dateOk: /^\d{4}-\d\d-\d\d$/.test(draft.time.date || "") && !isNaN(Date.parse(draft.time.date))

    function sync() {
        const saved = st.server || {}
        if (savedJson === "" || JSON.stringify(draft) === savedJson) draft = JSON.parse(JSON.stringify(saved))
        savedJson = JSON.stringify(saved)
    }
    Connections { target: backend; function onStateChanged() { page.sync() } }
    Component.onCompleted: sync()
    function set(path, v) {                       // set("time.mode", "date")
        const d = JSON.parse(JSON.stringify(draft)), keys = path.split(".")
        let o = d
        for (let i = 0; i < keys.length - 1; i++) o = o[keys[i]]
        if (o[keys[keys.length - 1]] === v) return
        o[keys[keys.length - 1]] = v
        draft = d
    }
    readonly property bool valid: (draft.time.mode !== "date" || dateOk) && !(mp.mode === "join" && !(mp.address || ""))
    function save() {
        if (!valid) { win.toast("error", page.mp.mode === "join" && !(page.mp.address || "") ? "Enter the address of the host PC."
                                                                                       : "Enter the date as year-month-day, for example 2026-06-02."); return }
        if (backend.saveServer(draft)) win.toast("ok", "Server settings saved." + (st.running ? " Restart the game to apply them." : ""))
    }
    Shortcut { sequence: "Ctrl+S"; enabled: page.visible && page.dirty; onActivated: page.save() }
    Binding { target: win; property: "bottomInset"; value: page.dirty && page.visible ? 84 : 0 }

    // a choice card (the built-in server, or a hosted one that is not available yet)
    component Choice: Rectangle {
        id: ch
        property string title
        property string detail
        property bool on: false
        property bool available: true
        signal picked()
        height: 96; radius: Theme.radius
        opacity: available ? 1 : Theme.disabledOpacity
        color: on ? Theme.accentSoft : ca.containsMouse && available ? Theme.cardHover : Theme.bg2
        border.width: on ? 2 : 1
        border.color: on ? Theme.accent : ca.containsMouse && available ? Theme.lineHi : Theme.line
        Column {
            x: 14; y: 14; width: parent.width - 28; spacing: 6
            Row { spacing: 8
                Text { text: ch.title; color: ch.on ? Theme.accentText : Theme.text; font.family: Theme.display; font.pixelSize: 15; font.weight: Font.Bold }
                Icon { visible: ch.on; name: "check"; size: 15; color: Theme.accentText; anchors.verticalCenter: parent.verticalCenter }
                Chip { visible: !ch.available; text: "COMING LATER"; tint: Theme.muted; anchors.verticalCenter: parent.verticalCenter } }
            Text { text: ch.detail; color: Theme.muted; font.family: Theme.body; font.pixelSize: 12; width: parent.width; wrapMode: Text.WordWrap }
        }
        MouseArea { id: ca; anchors.fill: parent; hoverEnabled: true; enabled: ch.available
                    cursorShape: ch.available ? Qt.PointingHandCursor : Qt.ArrowCursor; onClicked: ch.picked() }
    }
    // a feature that needs a hosted server: shown, not usable
    component Later: Item {
        property string title
        property string detail
        property string icon
        property bool ready: false          // available now (an ON chip), or still to come (LATER, dimmed)
        width: parent ? parent.width : 400
        height: Math.max(40, lt.implicitHeight)
        opacity: ready ? 1 : Theme.disabledOpacity
        Rectangle { id: li; width: 32; height: 32; radius: Theme.radiusSm; color: Theme.bg2; anchors.verticalCenter: parent.verticalCenter
            Icon { anchors.centerIn: parent; name: parent.parent.icon; size: 16; color: Theme.muted } }
        Column {
            id: lt
            anchors.left: li.right; anchors.leftMargin: 12; anchors.right: lchip.left; anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter; spacing: 2
            Text { text: parent.parent.title; color: Theme.text; font.family: Theme.body; font.pixelSize: 14; font.weight: Font.Medium; width: parent.width; wrapMode: Text.WordWrap }
            Text { text: parent.parent.detail; color: Theme.dim; font.family: Theme.body; font.pixelSize: 12; width: parent.width; wrapMode: Text.WordWrap }
        }
        Chip { id: lchip; text: parent.ready ? "ON" : "LATER"; tint: parent.ready ? Theme.green : Theme.muted
               anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter }
    }

    PageHeader {
        id: header
        x: page.pad; y: 28; width: page.width - 2 * page.pad
        bleed: page.pad
        scrolled: scroller.contentY > 2
        title: "Server"; subtitle: "What answers the game in place of EA's closed servers. Applied the next time the game starts."
        Btn { text: "Restore defaults"; icon: "refresh"; kind: "ghost"; tip: "Back to the default server settings (not saved until you press Save)"
              onClicked: page.draft = JSON.parse(JSON.stringify(page.st.serverDefaults)) }
    }
    Flickable {
        WheelScroll {}
        id: scroller
        objectName: "serverScroll"
        anchors.top: header.bottom; anchors.topMargin: 16
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        contentHeight: col.implicitHeight + 120
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        C.ScrollBar.vertical: ScrollBarV {}
        Column {
            id: col
            x: page.pad; y: 4; width: parent.width - 2 * page.pad
            spacing: 18

            Section {
                icon: "server"; title: "Connection"; subtitle: "Which server the game talks to"
                Grid {
                    id: sgrid
                    width: parent.width
                    columns: width >= 620 ? 2 : 1
                    columnSpacing: 12; rowSpacing: 12
                    Choice {
                        width: (sgrid.width - (sgrid.columns - 1) * 12) / sgrid.columns
                        title: "Built-in server"; on: true
                        detail: "Runs inside this launcher on this PC. Answers the game's clock and offers. Nothing is sent anywhere."
                    }
                    Choice {
                        width: (sgrid.width - (sgrid.columns - 1) * 12) / sgrid.columns
                        title: "Hosted server"; available: false
                        detail: "A server on the internet, shared with other players. Needed for new events and leaderboards."
                    }
                }
                SettingRow {
                    label: "Server address"; hint: "Only for a hosted server."
                    opacity: Theme.disabledOpacity; enabled: false
                    Field { anchors.verticalCenter: parent.verticalCenter; width: Math.min(parent.width, 340); placeholder: "https://"; icon: "globe" }
                }
                SettingRow {
                    label: "Play offline"; hint: "The server does not answer, as with no connection. The game clock is not shared, so daily rewards and timed events wait."
                    Toggle { anchors.verticalCenter: parent.verticalCenter; checked: !!page.draft.offline; onToggled: (c) => page.set("offline", c) }
                }
            }

            Section {
                icon: "clock"; title: "Game clock"; subtitle: "The time the server tells the game"
                opacity: page.draft.offline ? Theme.disabledOpacity : 1
                SettingRow {
                    label: "Clock"; hint: "Daily races, daily rewards, limited time series and championships follow it."
                    Segmented { anchors.verticalCenter: parent.verticalCenter
                        model: [{ value: "real", label: "Real time" }, { value: "date", label: "From a date" }, { value: "offset", label: "Shifted" }]
                        value: page.draft.time.mode; onPicked: (v) => page.set("time.mode", v) }
                }
                SettingRow {
                    visible: page.draft.time.mode === "date"
                    label: "Start date"; hint: "The clock starts on this day, at the current time of day, and runs normally."
                    Field { anchors.verticalCenter: parent.verticalCenter; width: 180; placeholder: "2026-06-02"; icon: "clock"
                            text: page.draft.time.date || ""; invalid: page.draft.time.date !== "" && !page.dateOk
                            onEdited: (t) => page.set("time.date", t) }
                }
                SettingRow {
                    visible: page.draft.time.mode === "offset"
                    label: "Shift by"; hint: "Days ahead of the real date, or behind it with a minus sign."
                    Field { anchors.verticalCenter: parent.verticalCenter; width: 140; numeric: true; negative: true; suffix: "days"
                            text: String(page.draft.time.offset_days || 0)
                            onEdited: (t) => { const n = parseInt(t); if (!isNaN(n)) page.set("time.offset_days", n) } }
                }
                SettingRow {
                    label: "The game will see"
                    Text { anchors.verticalCenter: parent.verticalCenter; width: parent.width; wrapMode: Text.WordWrap
                           text: page.valid && page.preview.now ? new Date(page.preview.now).toLocaleString(Theme.locale, "dddd d MMMM yyyy, HH:mm") : "Enter a valid date"
                           color: page.valid ? Theme.text : Theme.red; font.family: Theme.body; font.pixelSize: 14; font.weight: Font.DemiBold }
                }
                Text {
                    width: parent.width; wrapMode: Text.WordWrap
                    text: "Going back to a date the game data knows can bring back events from that time. Timers already running in the game, such as deliveries and upgrades, follow the clock too."
                    color: Theme.dim; font.family: Theme.body; font.pixelSize: 12
                }
            }

            Section {
                icon: "gift"; title: "Free help"; subtitle: "What the game gives for watching a video"
                SettingRow {
                    label: "Video offers"
                    hint: "Crew members for a race, shorter waits for deliveries and upgrades, and drive points. Videos cannot play without their servers, so the reward is given at once."
                    Toggle { anchors.verticalCenter: parent.verticalCenter; checked: !!page.draft.rewards.rewarded_videos
                             onToggled: (c) => page.set("rewards.rewarded_videos", c) }
                }
                SettingRow {
                    label: "Crew hires per day"; hint: "The Manager (double R$), the Agent (double fame) and the Crew Chief (no repairs)."
                    opacity: page.draft.rewards.rewarded_videos ? 1 : Theme.disabledOpacity; enabled: !!page.draft.rewards.rewarded_videos
                    Field { anchors.verticalCenter: parent.verticalCenter; width: 140; numeric: true; suffix: "per day"
                            text: String(page.draft.rewards.crew_hires_per_day)
                            onEdited: (t) => page.set("rewards.crew_hires_per_day", Math.min(999, parseInt(t) || 0)) }
                }
                SettingRow {
                    label: "Drive points per day"; hint: "Extra drive points from video offers."
                    opacity: page.draft.rewards.rewarded_videos ? 1 : Theme.disabledOpacity; enabled: !!page.draft.rewards.rewarded_videos
                    Field { anchors.verticalCenter: parent.verticalCenter; width: 140; numeric: true; suffix: "per day"
                            text: String(page.draft.rewards.drive_points_per_day)
                            onEdited: (t) => page.set("rewards.drive_points_per_day", Math.min(999, parseInt(t) || 0)) }
                }
            }

            Section {
                icon: "gamepad"; title: "Multiplayer"; subtitle: "Race other players in Online Multiplayer, on this PC or your home network"
                opacity: page.draft.offline ? Theme.disabledOpacity : 1
                SettingRow {
                    label: "This PC"
                    hint: page.mp.mode === "host" ? "Runs the multiplayer server. Players on other PCs join it."
                        : page.mp.mode === "join" ? "Races on the server of another PC."
                        : "Online Multiplayer is not available in the game."
                    Segmented { anchors.verticalCenter: parent.verticalCenter
                        model: [{ value: "host", label: "Host" }, { value: "join", label: "Join another PC" }, { value: "off", label: "Off" }]
                        value: page.mp.mode || "host"; onPicked: (v) => page.set("multiplayer.mode", v) }
                }
                SettingRow {
                    visible: page.mp.mode === "join"
                    label: "Host address"; hint: "The address the host PC shows on its Server page."
                    Field { anchors.verticalCenter: parent.verticalCenter; width: Math.min(parent.width, 260); icon: "network"
                            placeholder: "192.168.1.20"; text: page.mp.address || ""; invalid: (page.mp.address || "") === ""
                            onEdited: (t) => page.set("multiplayer.address", t.trim()) }
                }
                SettingRow {
                    visible: page.mp.mode === "host"
                    label: "Others join with"
                    hint: "On the other PCs: Server page, Multiplayer, Join another PC, and this address."
                    Column {
                        anchors.verticalCenter: parent.verticalCenter; spacing: 4
                        Repeater {
                            model: page.preview.lan || []
                            delegate: Row {
                                required property var modelData
                                spacing: 8
                                Text { text: modelData.ip; color: modelData.kind === "vpn" ? Theme.muted : Theme.text
                                       font.family: Theme.mono; font.pixelSize: 14; font.weight: Font.DemiBold }
                                Chip { text: modelData.kind === "vpn" ? "VPN" : modelData.kind === "wifi" ? "WI-FI" : "CABLE"
                                       tint: modelData.kind === "vpn" ? Theme.muted : Theme.accentText; anchors.verticalCenter: parent.verticalCenter }
                            }
                        }
                        Text { visible: (page.preview.lan || []).length === 0; text: "No network found"; color: Theme.muted
                               font.family: Theme.body; font.pixelSize: 13 }
                    }
                }
                SettingRow {
                    visible: page.mp.mode === "host"
                    label: "Bots"
                    hint: "Join a player who waits alone. They come from a roster of 100 drivers, each with a name, a picture, a favourite car and a rating."
                    Segmented { anchors.verticalCenter: parent.verticalCenter
                        model: [{ value: 0, label: "Off" }, { value: 1, label: "1" }, { value: 3, label: "3" }, { value: 7, label: "7" }]
                        value: page.mp.bots === undefined ? 3 : page.mp.bots; onPicked: (v) => page.set("multiplayer.bots", v) }
                }
                SettingRow {
                    visible: page.mp.mode === "host" && page.mp.bots !== 0
                    label: "Bot level"
                    hint: "Bots are picked near your rating: the higher you climb, the faster they drive. The level moves them below or above you."
                    Segmented { anchors.verticalCenter: parent.verticalCenter
                        model: [{ value: "easy", label: "Easy" }, { value: "medium", label: "Medium" },
                                { value: "hard", label: "Hard" }, { value: "pro", label: "Pro" }]
                        value: page.mp.bot_level || "hard"; onPicked: (v) => page.set("multiplayer.bot_level", v) }
                }
                SettingRow {
                    visible: page.mp.mode === "host"
                    label: "Server"
                    Row {
                        anchors.verticalCenter: parent.verticalCenter; spacing: 8
                        Chip { text: page.preview.mp && page.preview.mp.running ? "RUNNING" : "STARTS WITH THE GAME"
                               tint: page.preview.mp && page.preview.mp.running ? Theme.green : Theme.muted
                               anchors.verticalCenter: parent.verticalCenter }
                        Text { anchors.verticalCenter: parent.verticalCenter; color: Theme.muted; font.family: Theme.body; font.pixelSize: 13
                               text: page.mpPlayers > 0 ? page.mpPlayers + (page.mpPlayers === 1 ? " player online" : " players online") : "" }
                    }
                }
                Text {
                    width: parent.width; wrapMode: Text.WordWrap
                    text: "The week and the tracks follow the host's game clock, and the host keeps everyone's rating. The game uses UDP ports " + (page.mp.port || 60000) + " and " + ((page.mp.port || 60000) + 1) + " to the host, also during races (the host passes each player's moves to the others)."
                    color: Theme.dim; font.family: Theme.body; font.pixelSize: 12
                }
            }

            Section {
                id: gifts
                visible: page.mp.mode === "host"
                icon: "gift"; title: "Gifts"; subtitle: "Give a player gold, R$ or M$. They get it with a message at their next game start"
                property var info: ({ running: false, people: [], recent: [] })
                property string who: ""
                property int gold: 0
                property int rs: 0
                property int ms: 0
                property string note: ""
                function reload() { info = backend.giftsInfo() }
                Component.onCompleted: reload()
                onVisibleChanged: if (visible) reload()
                SettingRow {
                    label: "Player"; hint: gifts.info.running ? "Everyone who has played on this host, and the careers of this PC." : "The host is not running: it starts with a game. Start a game once, then give the gift."
                    SelectBox { anchors.verticalCenter: parent.verticalCenter; width: 260
                        model: gifts.info.people.map((p) => ({ value: p.id, label: p.name }))
                        value: gifts.who; onPicked: (v) => gifts.who = v }
                }
                SettingRow {
                    label: "Amount"
                    Row {
                        anchors.verticalCenter: parent.verticalCenter; spacing: 8
                        Field { width: 130; numeric: true; suffix: "gold"; text: String(gifts.gold); onEdited: (t) => gifts.gold = Math.min(100000, parseInt(t) || 0) }
                        Field { width: 150; numeric: true; suffix: "R$"; text: String(gifts.rs); onEdited: (t) => gifts.rs = Math.min(100000000, parseInt(t) || 0) }
                        Field { width: 150; numeric: true; suffix: "M$"; text: String(gifts.ms); onEdited: (t) => gifts.ms = Math.min(100000000, parseInt(t) || 0) }
                    }
                }
                SettingRow {
                    label: "Message"; hint: "Shown in the game with the gift."
                    Row {
                        anchors.verticalCenter: parent.verticalCenter; spacing: 8
                        Field { width: 320; placeholder: "Have fun"; text: gifts.note; onEdited: (t) => gifts.note = t }
                        Btn { text: "Give"; icon: "check"; kind: "primary"
                              available: gifts.who !== "" && (gifts.gold > 0 || gifts.rs > 0 || gifts.ms > 0)
                              onClicked: { if (backend.giveGift(gifts.who, gifts.gold, gifts.rs, gifts.ms, gifts.note)) { gifts.gold = 0; gifts.rs = 0; gifts.ms = 0; gifts.reload() } } }
                    }
                }
                Column {
                    width: parent.width; spacing: 0
                    Repeater {
                        model: gifts.info.recent
                        delegate: Rectangle {
                            required property var modelData
                            required property int index
                            width: parent.width; height: 34
                            color: index % 2 ? "transparent" : Theme.alpha(Theme.bg2, 0.6); radius: Theme.radiusXs
                            Text { x: 12; anchors.verticalCenter: parent.verticalCenter; width: parent.width * 0.3; elide: Text.ElideRight
                                   text: modelData.name; color: Theme.text; font.family: Theme.body; font.pixelSize: 13 }
                            Text { x: parent.width * 0.32; anchors.verticalCenter: parent.verticalCenter; width: parent.width * 0.45; elide: Text.ElideRight
                                   text: modelData.reward.replace(/type:wrench,qty:/g, "gold ").replace(/type:money,qty:/g, "R$ ").replace(/type:mdollars,qty:/g, "M$ ").replace(/;/g, ", ")
                                   color: Theme.muted; font.family: Theme.mono; font.pixelSize: 12 }
                            Chip { anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                                   text: modelData.taken ? "COLLECTED" : "WAITING"; tint: modelData.taken ? Theme.green : Theme.amber }
                        }
                    }
                }
            }

            Section {
                icon: "globe"; title: "Online features"; subtitle: "What the multiplayer host gives the games, shared by everyone on it"
                Later { ready: true; icon: "activity"; title: "Weekly time trial"
                        detail: "A new one every Monday, from the game's own, with its leaderboard and reward tiers." }
                Later { ready: true; icon: "activity"; title: "Leaderboards"
                        detail: "Online ratings and time trial times, with the roster's 100 drivers and everyone's picture." }
                Later { ready: true; icon: "network"; title: "Race Teams"
                        detail: "Create or join a team, the team wall, a weekly team challenge with gold prizes for the best teams." }
                Later { ready: true; icon: "network"; title: "Friends"
                        detail: "Everyone on the host: their best times on the career events, racing you as Time Shifted Multiplayer drivers, and the TSM leaderboard." }
                Later { ready: true; icon: "activity"; title: "Shop sales and achievements"
                        detail: "Weekly car, upgrade and weekend servicing sales, the same on every PC. Achievements kept per driver." }
                Later { icon: "flag"; title: "New time limited events"; detail: "Events with stages and rewards. Past ones can run again from the Events page." }
            }

            Section {
                icon: "info"; title: "What the game is told"; subtitle: "Values the game reads from its online configuration"
                Column {
                    width: parent.width; spacing: 0
                    Repeater {
                        model: page.preview.remote || []
                        delegate: Rectangle {
                            required property var modelData
                            required property int index
                            width: parent.width; height: 34
                            color: index % 2 ? "transparent" : Theme.alpha(Theme.bg2, 0.6); radius: Theme.radiusXs
                            Text { x: 12; anchors.verticalCenter: parent.verticalCenter; width: parent.width * 0.6; elide: Text.ElideRight
                                   text: modelData.key; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 12 }
                            Text { anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                                   text: modelData.value; color: Theme.text; font.family: Theme.mono; font.pixelSize: 12 }
                        }
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------------- floating save bar
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: page.dirty ? parent.height - height - 24 : parent.height + 20
        Behavior on y { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
        width: barRow.implicitWidth + 32; height: 60; radius: Theme.radius
        color: Theme.panel; border.color: Theme.lineHi
        Row {
            id: barRow
            anchors.centerIn: parent; spacing: 12
            Rectangle { width: 8; height: 8; radius: 4; color: Theme.amber; anchors.verticalCenter: parent.verticalCenter }
            Text { text: "You have unsaved changes"; color: Theme.text; font.family: Theme.body; font.pixelSize: 14; anchors.verticalCenter: parent.verticalCenter }
            Item { width: 16; height: 1 }
            Btn { text: "Revert"; kind: "ghost"; onClicked: page.draft = JSON.parse(page.savedJson) }
            Btn { text: "Save changes"; icon: "check"; kind: "primary"; tip: "Ctrl+S"; available: page.valid; onClicked: page.save() }
        }
    }
}
