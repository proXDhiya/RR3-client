import QtQuick
import QtQuick.Controls.Basic as C

// Home: banner with the Play button and quick frame-rate/quality/display choice, then career, session and PC cards.
// Everything flows: the banner wraps its rows and the cards go from three columns to two to one.
Flickable {
    WheelScroll {}
    id: page
    contentHeight: col.implicitHeight + 56
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    C.ScrollBar.vertical: ScrollBarV {}
    readonly property var st: backend.state || ({})
    readonly property var cfg: st.settings || ({})
    readonly property bool running: !!st.running
    readonly property var live: backend.live || ({})
    readonly property var sys: backend.system || ({})
    readonly property var last: (backend.sessions || [])[0]
    readonly property bool ready: !!st.libs && !!st.dataReady
    readonly property real pad: width < 760 ? 20 : 32
    property var fpsHistory: []
    Connections {
        target: backend
        function onLiveChanged() {
            if (backend.live && backend.live.fps !== undefined)
                page.fpsHistory = page.fpsHistory.concat([backend.live.fps]).slice(-120)
        }
    }
    function quickSave(key, value) {
        const s = Object.assign({}, page.cfg); s[key] = value
        if (backend.saveSettings(s)) win.toast("ok", "Saved. " + (page.running ? "Applies the next time the game starts." : "Ready for your next race."))
    }

    Column {
        id: col
        x: page.pad; y: 28
        width: page.width - 2 * page.pad
        spacing: 20

        // ---------------------------------------------------------------- banner (dark in both themes)
        Rectangle {
            id: hero
            width: parent.width
            height: heroCol.y + heroCol.height + quick.height + 3
            readonly property color textOnDark: "#f2f4f7"
            readonly property color mutedOnDark: "#a3b3ca"
            readonly property bool small: width < 720
            readonly property real inset: small ? 22 : 40
            radius: Theme.radius
            clip: true
            color: "#07101f"
            border.color: Theme.line
            Image {                                   // latest gameplay frame, captured while you play
                anchors.fill: parent
                source: page.st.hero || ""
                fillMode: Image.PreserveAspectCrop
                visible: status === Image.Ready
                opacity: 0.55
                asynchronous: true
            }
            Rectangle {                               // art when there is no gameplay frame yet: racing stripes
                anchors.fill: parent
                visible: !page.st.hero
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "#050b17" }
                    GradientStop { position: 0.6; color: "#0a1c42" }
                    GradientStop { position: 1; color: "#0d3584" }
                }
                Repeater {
                    model: 5
                    Rectangle {
                        required property int index
                        width: 70 - index * 10; height: hero.height * 2
                        x: hero.width * 0.62 + index * 64; y: -hero.height * 0.5
                        rotation: 24
                        color: Theme.alpha(index % 2 ? "#5090f0" : "#035eee", 0.08 + index * 0.03)
                    }
                }
            }
            Rectangle {                               // readability gradient
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "#f2050b17" }
                    GradientStop { position: 0.55; color: "#a0050b17" }
                    GradientStop { position: 1; color: "#10050b17" }
                }
            }

            Column {
                id: heroCol
                x: hero.inset; y: hero.small ? 24 : 40
                width: hero.width - 2 * hero.inset
                spacing: hero.small ? 22 : 30
                bottomPadding: hero.small ? 24 : 34
                Row {
                    width: parent.width
                    spacing: hero.small ? 16 : 26
                    Image {
                        id: gameIcon
                        source: page.st.icon || ""
                        width: hero.small ? 72 : 112; height: width; sourceSize.width: 224
                        smooth: true; mipmap: true
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Column {
                        width: parent.width - gameIcon.width - parent.spacing
                        spacing: 6
                        anchors.verticalCenter: parent.verticalCenter
                        Text { text: "REAL RACING 3"; color: hero.textOnDark; font.family: Theme.display; font.weight: Font.Bold; font.letterSpacing: 1
                               font.pixelSize: hero.width < 560 ? 26 : hero.width < 820 ? 34 : 46
                               width: parent.width; elide: Text.ElideRight }
                        Text { text: "Version 14.0.1"; color: hero.mutedOnDark; font.family: Theme.body; font.pixelSize: 14 }
                    }
                }
                Flow {
                    width: parent.width
                    spacing: 24
                    Item {
                        id: playWrap
                        width: hero.small ? Math.min(parent.width, 260) : 300; height: hero.small ? 58 : 70
                        opacity: page.ready || page.running ? 1 : 0.45
                        Rectangle {
                            anchors.fill: parent
                            radius: Theme.radius
                            color: page.running ? (playArea.containsMouse ? "#3a2330" : "#1c2638")
                                                : (playArea.containsMouse ? "#3a83ff" : "#1f6fff")
                            border.width: page.running ? 1 : 0
                            border.color: "#a0ff4757"
                            Behavior on color { enabled: !Theme.switching; ColorAnimation { duration: Theme.fast } }
                            Row {
                                anchors.centerIn: parent
                                spacing: 14
                                Icon { name: page.running ? "stop" : "play"; size: hero.small ? 20 : 24; color: "white"; anchors.verticalCenter: parent.verticalCenter }
                                Text { text: page.running ? "STOP" : "PLAY"; color: "white"; font.family: Theme.display; font.weight: Font.Bold; font.letterSpacing: 3
                                       font.pixelSize: hero.small ? 22 : 26; anchors.verticalCenter: parent.verticalCenter }
                            }
                        }
                        MouseArea {
                            id: playArea
                            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (page.running) backend.stop()
                                else if (!page.ready) win.toast("error", "Game data is missing. Import it in Settings → Game files.")
                                else backend.play()
                            }
                        }
                    }
                    Column {                    // only while playing: how long, and that Stop saves first
                        visible: page.running
                        width: Math.min(parent.width, Math.max(240, parent.width - playWrap.width - 24))
                        height: playWrap.height
                        spacing: 4
                        Item { width: 1; height: Math.max(0, (parent.height - 44) / 2) }
                        Text { text: "Playing for " + Theme.fmtDur(page.live.uptime_s || 0); color: hero.textOnDark; font.family: Theme.body; font.pixelSize: 14; font.weight: Font.DemiBold }
                        Text { text: "Stop closes the game after it saves."; color: hero.mutedOnDark; font.family: Theme.body; font.pixelSize: 13 }
                    }
                }
            }

            // ------------------------------------------------ quick settings (wraps onto more rows when narrow)
            Rectangle {
                id: quick
                y: heroCol.y + heroCol.height
                width: parent.width; height: quickFlow.height + 28
                color: "#a0050c1a"
                Rectangle { width: parent.width; height: 1; color: "#1a2840" }
                Flow {
                    id: quickFlow
                    x: hero.inset; y: 14
                    width: parent.width - 2 * hero.inset
                    spacing: 28
                    component QuickGroup: Column {
                        property string title
                        default property alias body: holder.data
                        spacing: 6
                        Text { text: parent.title; color: hero.mutedOnDark; font.family: Theme.body; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1.2 }
                        Item { id: holder; width: childrenRect.width; height: childrenRect.height }
                    }
                    QuickGroup {
                        title: "FRAME RATE"
                        Segmented { small: true; onDark: true
                            model: [{ value: 30, label: "30" }, { value: 60, label: "60" }, { value: 120, label: "120" }, { value: 144, label: "144" }, { value: 0, label: "∞" }]
                            value: page.cfg.fps_cap; onPicked: (v) => page.quickSave("fps_cap", v) }
                    }
                    QuickGroup {
                        title: "QUALITY"
                        Segmented { small: true; onDark: true
                            model: [{ value: "low", label: "Low" }, { value: "medium", label: "Medium" }, { value: "high", label: "High" }, { value: "ultra", label: "Ultra" }]
                            value: page.cfg.quality; onPicked: (v) => page.quickSave("quality", v) }
                    }
                    QuickGroup {
                        title: "DISPLAY"
                        Segmented { small: true; onDark: true
                            model: [{ value: false, label: "Window" }, { value: true, label: "Fullscreen" }]
                            value: !!page.cfg.fullscreen; onPicked: (v) => page.quickSave("fullscreen", v) }
                    }
                }
            }
            Rectangle {                               // accent line
                anchors.bottom: parent.bottom; width: parent.width; height: 3
                gradient: Gradient { orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "#1f6fff" } GradientStop { position: 0.5; color: "#62a8ff" } GradientStop { position: 1; color: "transparent" } }
            }
        }

        // ---------------------------------------------------------------- setup banner
        Rectangle {
            visible: !page.ready && !page.running
            width: parent.width; height: setupFlow.height + 28; radius: Theme.radius
            color: Theme.alpha(Theme.amber, 0.08); border.color: Theme.alpha(Theme.amber, 0.35)
            Flow {
                id: setupFlow
                x: 18; y: 14; width: parent.width - 36
                spacing: 14
                Row {
                    spacing: 12
                    width: Math.min(setupFlow.width, setupText.implicitWidth + 32)
                    Icon { name: "alert"; color: Theme.amber; size: 20; anchors.verticalCenter: parent.verticalCenter }
                    Text {
                        id: setupText
                        width: parent.width - 32
                        text: !page.st.libs ? "The game is not installed yet. Run bin/rr3-install with your APK."
                             : "The game's downloaded data (cars, tracks, audio) is missing. Import it from a phone copy."
                        color: Theme.text; font.family: Theme.body; font.pixelSize: 14; wrapMode: Text.WordWrap
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
                Btn { visible: !!page.st.libs; text: "Import from .zip"; icon: "download"; kind: "primary"; small: true; onClicked: backend.importGameData("zip") }
                Btn { visible: !!page.st.libs; text: "Import from folder"; icon: "folder"; small: true; onClicked: backend.importGameData("folder") }
            }
        }

        // ---------------------------------------------------------------- cards: 3, 2 or 1 per row
        Grid {
            id: cards
            width: parent.width
            columns: width >= 980 ? 3 : width >= 620 ? 2 : 1
            columnSpacing: 18; rowSpacing: 18
            readonly property real cw: (width - (columns - 1) * columnSpacing) / columns
            Card {
                width: cards.cw; height: 190
                hoverable: true
                onClicked: win.page = "careers"
                Column {
                    anchors.fill: parent; spacing: 12
                    CardHead { icon: "flag"; title: "Career"; link: "Switch" }
                    Text { text: page.st.active ? page.st.active.name : "No career yet"; color: Theme.text; font.family: Theme.display; font.pixelSize: 22
                           font.weight: Font.Bold; width: parent.width; elide: Text.ElideRight }
                    Text { text: page.st.active ? "Last saved " + Theme.ago(page.st.active.modified) : "Press Play: a fresh career is created for you."
                           color: Theme.muted; font.family: Theme.body; font.pixelSize: 13; width: parent.width; wrapMode: Text.WordWrap }
                    Text { visible: !!(page.st.active && page.st.active.notes); text: page.st.active ? page.st.active.notes : ""
                           color: Theme.dim; font.family: Theme.body; font.pixelSize: 13; width: parent.width; elide: Text.ElideRight; maximumLineCount: 2; wrapMode: Text.WordWrap }
                }
            }
            Card {
                width: cards.cw; height: 190
                hoverable: true
                onClicked: win.page = page.running ? "performance" : "logs"
                Column {
                    anchors.fill: parent; spacing: 10
                    CardHead { icon: "activity"; title: page.running ? "Live" : "Last session"; link: page.running ? "Performance" : "Logs" }
                    Row {
                        visible: page.running
                        spacing: 6
                        Text { id: fpsBig; text: (page.live.fps || 0).toFixed(0); color: (page.live.fps || 0) >= 55 ? Theme.green : (page.live.fps || 0) >= 28 ? Theme.amber : Theme.red
                               font.family: Theme.display; font.pixelSize: 40; font.weight: Font.Bold }
                        Text { text: "FPS"; color: Theme.muted; font.family: Theme.body; font.pixelSize: 13; font.weight: Font.Bold; anchors.baseline: fpsBig.baseline }
                        Text { text: "   " + ((page.live.frame_ms || {}).avg || 0).toFixed(1) + " ms"; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 13
                               anchors.baseline: fpsBig.baseline }
                    }
                    LineChart { visible: page.running; compact: true; width: parent.width; height: 50
                                series: [{ label: "", color: Theme.green, values: page.fpsHistory }] }
                    Column {
                        visible: !page.running
                        spacing: 8; width: parent.width
                        Row {
                            spacing: 10
                            Chip { text: page.last ? (page.last.status || "").toUpperCase() : "NONE"; tint: Theme.statusColor(page.last ? page.last.status : "") }
                            Text { text: page.last ? Theme.ago(page.last.started) : ""; color: Theme.muted; font.family: Theme.body; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter }
                        }
                        Text { visible: !!page.last; color: Theme.text; font.family: Theme.body; font.pixelSize: 13; width: parent.width; wrapMode: Text.WordWrap
                               text: page.last ? (page.last.duration_s ? Theme.fmtDur(page.last.duration_s) + " played" : "") + ((page.last.stats || {}).fps_avg ? "  ·  " + page.last.stats.fps_avg + " fps average" : "") : "" }
                        Text { text: page.last ? (page.last.errors || 0) + " errors  ·  " + (page.last.warnings || 0) + " warnings" : "Your play sessions will show up here."
                               color: Theme.muted; font.family: Theme.body; font.pixelSize: 13; width: parent.width; wrapMode: Text.WordWrap }
                    }
                }
            }
            Card {
                width: cards.cw; height: 190
                Column {
                    anchors.fill: parent; spacing: 11
                    CardHead { icon: "chip"; title: "This PC" }
                    Text { text: ((page.running ? page.live.gpu : page.sys.gpu) || {}).name || "GPU"; color: Theme.text; font.family: Theme.body; font.pixelSize: 14; font.weight: Font.DemiBold
                           width: parent.width; elide: Text.ElideRight }
                    component Meter: Column {
                        property string label
                        property real pct
                        property string detail
                        property color tint: Theme.cyan
                        width: parent.width; spacing: 4
                        Item { width: parent.width; height: 16
                            Text { text: label; color: Theme.muted; font.family: Theme.body; font.pixelSize: 12 }
                            Text { text: detail; color: Theme.text; font.family: Theme.mono; font.pixelSize: 12; anchors.right: parent.right } }
                        Rectangle { width: parent.width; height: 5; radius: 3; color: Theme.track
                            Rectangle { height: parent.height; radius: 3; color: tint; width: parent.width * Math.max(0, Math.min(1, pct / 100))
                                        Behavior on width { NumberAnimation { duration: 400; easing.type: Easing.OutCubic } } } }
                    }
                    Meter {
                        readonly property var g: (page.running ? page.live.gpu : page.sys.gpu) || {}
                        label: "GPU"; pct: g.util_pct || 0; tint: Theme.green
                        detail: (g.util_pct !== undefined ? g.util_pct + "%" : "n/a") + (g.temp_c !== undefined ? "  ·  " + g.temp_c + "°C" : "")
                    }
                    Meter {
                        readonly property real p: page.running ? ((page.live.cpu || {}).system_pct || 0) : (page.sys.cpuPct || 0)
                        label: "CPU"; pct: p; tint: Theme.cyan; detail: p.toFixed(0) + "%"
                    }
                    Meter {
                        readonly property real used: page.running ? ((page.live.memory || {}).system_used_mb || 0) : (page.sys.memUsed || 0)
                        readonly property real tot: page.running ? ((page.live.memory || {}).system_total_mb || 1) : (page.sys.memTotal || 1)
                        label: "Memory"; pct: used / tot * 100; tint: Theme.violet
                        detail: (used / 1024).toFixed(1) + " / " + (tot / 1024).toFixed(0) + " GB"
                    }
                }
            }
        }
    }
}
