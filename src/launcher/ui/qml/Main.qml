import QtQuick
import QtQuick.Window

// RR3 Launcher main window: custom title bar, navigation rail, five pages, notifications.
Window {
    id: win
    width: 1320; height: 840
    minimumWidth: 760; minimumHeight: 540
    visible: true
    title: "RR3 Launcher"
    color: Theme.bg
    flags: Qt.Window | Qt.FramelessWindowHint

    property string page: "home"
    readonly property double startedAt: Date.now()
    property bool timing: false
    readonly property var st: backend.state || ({})
    readonly property bool running: !!st.running
    readonly property bool maximized: visibility === Window.Maximized
    readonly property bool railCompact: width < 1060                  // icons only

    FontLoader { id: displayFont; source: win.st.fontDisplay || "" }
    Binding { target: Theme; property: "mode"; value: (win.st.settings || {}).appearance || "system" }
    Binding { target: Theme; property: "display"; value: displayFont.status === FontLoader.Ready ? displayFont.name : "Inter"; when: true }

    Timer { interval: 20000; repeat: true; running: true; onTriggered: Theme.now = Date.now() }
    function toast(kind, text) { toasts.insert(0, { kind: kind, text: text, born: Date.now() }) }
    Connections {
        target: backend
        function onNotify(kind, text) { win.toast(kind, text) }
        function onGameExited(code, info) {
            if (code === 0 || code === 130 || code === -15) win.toast("ok", "Game closed. Your progress is saved in your career.")
            else { crashDialog.message = "Real Racing 3 stopped unexpectedly (exit code " + code + "). Your progress up to the last save point is kept. The session log has the details."; crashDialog.open() }
        }
    }

    Rectangle {                                    // window edge
        anchors.fill: parent
        color: "transparent"
        border.color: win.maximized ? "transparent" : Theme.lineHi
        z: 900
    }

    // ------------------------------------------------------------------ title bar
    Rectangle {
        id: titlebar
        width: parent.width; height: 46
        color: Theme.bg
        z: 10
        Row {
            x: 18; anchors.verticalCenter: parent.verticalCenter
            spacing: 10
            Image {
                source: win.st.icon || ""
                width: 24; height: 24; sourceSize.width: 48; smooth: true; mipmap: true
                anchors.verticalCenter: parent.verticalCenter
                visible: status === Image.Ready
            }
            Text {
                text: "RR3"
                color: Theme.text; font.family: Theme.display; font.pixelSize: 15; font.weight: Font.Bold; font.letterSpacing: 1
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                text: "LAUNCHER"
                color: Theme.accentText; font.family: Theme.display; font.pixelSize: 15; font.weight: Font.Bold; font.letterSpacing: 1
                anchors.verticalCenter: parent.verticalCenter
            }
        }
        DragHandler { target: null; onActiveChanged: if (active) win.startSystemMove() }
        TapHandler { onDoubleTapped: win.maximized ? win.showNormal() : win.showMaximized() }
        Chip {                                     // only says something when there is something to say
            anchors.centerIn: parent
            visible: win.width >= 820 && (win.running || backend.busy !== "")
            text: win.running ? "IN GAME  ·  " + (win.st.active ? win.st.active.name.toUpperCase() : "") + "  ·  " + Theme.fmtDur((backend.live || {}).uptime_s || 0)
                              : backend.busy.toUpperCase()
            tint: win.running ? Theme.green : Theme.amber
            pulse: true
        }
        Row {
            anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Repeater {
                model: [{ a: "min", i: "minimize", t: "Minimize" }, { a: "max", i: win.maximized ? "restore" : "maximize", t: win.maximized ? "Restore" : "Maximize" },
                        { a: "close", i: "close", t: "Close" }]
                delegate: Rectangle {
                    required property var modelData
                    width: 42; height: 32; radius: Theme.radiusSm
                    color: wm.containsMouse ? (modelData.a === "close" ? Theme.red : Theme.hoverLayer) : "transparent"
                    Behavior on color { enabled: !Theme.switching; ColorAnimation { duration: Theme.fast } }
                    Icon { anchors.centerIn: parent; name: modelData.i; size: 15
                           color: wm.containsMouse ? (modelData.a === "close" ? "white" : Theme.text) : Theme.muted }
                    MouseArea {
                        id: wm; anchors.fill: parent; hoverEnabled: true
                        onClicked: modelData.a === "min" ? win.showMinimized() : modelData.a === "max" ? (win.maximized ? win.showNormal() : win.showMaximized()) : win.close()
                    }
                    ToolTipBubble { text: modelData.t; shown: wm.containsMouse; y: parent.height + 6 }
                }
            }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
    }

    // ------------------------------------------------------------------ navigation rail
    Rectangle {
        id: rail
        z: 5                                       // its hover labels float over the pages
        y: titlebar.height; width: win.railCompact ? 68 : 228; height: parent.height - titlebar.height
        color: Theme.bg
        Column {
            y: 18; width: parent.width
            spacing: 4
            Repeater {
                model: [{ k: "home", t: "Home", i: "home" }, { k: "careers", t: "Careers", i: "archive" },
                        { k: "settings", t: "Settings", i: "sliders" }, { k: "events", t: "Events", i: "flag" }, { k: "server", t: "Server", i: "server" },
                        { k: "performance", t: "Performance", i: "activity" },
                        { k: "logs", t: "Logs", i: "logs" }, { k: "help", t: "Help", i: "info" }]
                delegate: NavItem {
                    required property var modelData
                    required property int index
                    icon: modelData.i; text: modelData.t; key: "Ctrl " + (index + 1); compact: win.railCompact
                    active: win.page === modelData.k
                    badge: modelData.k === "performance" && win.running
                    onClicked: win.page = modelData.k
                }
            }
        }
        Column {
            anchors.bottom: parent.bottom; anchors.bottomMargin: 18
            x: win.railCompact ? 0 : 22; width: win.railCompact ? parent.width : parent.width - 44
            spacing: 10
            visible: !win.railCompact
            Rectangle { width: parent.width; height: 1; color: Theme.line }
            Row {
                spacing: 8
                Rectangle { width: 8; height: 8; radius: 4; anchors.verticalCenter: parent.verticalCenter
                            color: win.st.libs && win.st.dataReady ? Theme.green : Theme.amber }
                Text {
                    text: win.st.libs && win.st.dataReady ? "Game ready" + (win.st.dataBytes > 0 ? " · " + Theme.fmtSize(win.st.dataBytes) : "")
                         : win.st.libs ? "Game data missing" : "Not installed"
                    color: Theme.muted; font.family: Theme.body; font.pixelSize: 12
                }
            }
            Text { text: "Real Racing 3 v14.0.1 · Launcher " + (win.st.version || ""); color: Theme.dim; font.family: Theme.body; font.pixelSize: 11 }
        }
        Rectangle {
            visible: win.railCompact
            anchors.bottom: parent.bottom; anchors.bottomMargin: 24; anchors.horizontalCenter: parent.horizontalCenter
            width: 10; height: 10; radius: 5
            color: win.st.libs && win.st.dataReady ? Theme.green : Theme.amber
            HoverHandler { id: dotHover }
            ToolTipBubble { side: "right"; text: win.st.libs && win.st.dataReady ? "Game ready" + (win.st.dataBytes > 0 ? " · " + Theme.fmtSize(win.st.dataBytes) : "") : "Game data missing"; shown: dotHover.hovered }
        }
        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.line }
    }

    // ------------------------------------------------------------------ pages
    Item {
        id: pages
        x: rail.width; y: titlebar.height
        width: parent.width - rail.width; height: parent.height - titlebar.height
        clip: true
        // Pages are built the first time they are opened (start-up only builds Home), then kept.
        component PageSlot: Item {
            id: slot
            property string key
            property Component page
            property bool wanted: win.page === key
            anchors.fill: parent
            visible: opacity > 0.01
            opacity: wanted && loader.status === Loader.Ready ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
            onWantedChanged: if (wanted) loader.active = true
            Loader {
                id: loader
                anchors.fill: parent
                active: slot.wanted
                sourceComponent: slot.page
                onLoaded: if (win.timing) console.log("page", slot.key, "built at", Date.now() - win.startedAt, "ms")
            }
        }
        PageSlot { key: "home"; page: Component { HomePage {} } }
        PageSlot { key: "careers"; page: Component { CareersPage {} } }
        PageSlot { key: "settings"; page: Component { SettingsPage {} } }
        PageSlot { key: "events"; page: Component { EventsPage {} } }
        PageSlot { key: "server"; page: Component { ServerPage {} } }
        PageSlot { key: "performance"; page: Component { PerformancePage {} } }
        PageSlot { key: "logs"; page: Component { LogsPage {} } }
        PageSlot { key: "help"; page: Component { HelpPage {} } }
    }

    // ------------------------------------------------------------------ notifications (bottom centre, newest at the bottom)
    property int bottomInset: 0                    // space a page keeps at the bottom (the settings save bar)
    ListModel { id: toasts }
    function trimToasts() { while (toasts.count > 3) toasts.remove(0) }
    Timer {
        interval: 400; repeat: true; running: toasts.count > 0
        onTriggered: { for (let i = toasts.count - 1; i >= 0; i--) if (Date.now() - toasts.get(i).born > (toasts.get(i).kind === "error" ? 9000 : 5000)) toasts.remove(i) }
    }
    Column {
        anchors.horizontalCenter: pages.horizontalCenter
        anchors.bottom: parent.bottom; anchors.bottomMargin: 20 + win.bottomInset
        Behavior on anchors.bottomMargin { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
        spacing: Theme.s2; z: 800
        Repeater {
            model: toasts
            delegate: Rectangle {
                id: toast
                required property string kind
                required property string text
                required property int index
                readonly property color tint: kind === "error" ? Theme.red : kind === "ok" ? Theme.green : Theme.accentText
                width: Math.min(520, pages.width - 48, msg.implicitWidth + 96); height: Math.max(48, msg.implicitHeight + 26)
                radius: Theme.radiusSm; color: Theme.panel; border.color: Theme.lineHi
                opacity: 0; Component.onCompleted: { opacity = 1; win.trimToasts() }
                Behavior on opacity { NumberAnimation { duration: Theme.normal } }
                Icon { x: Theme.s4; anchors.verticalCenter: parent.verticalCenter; size: 18; color: toast.tint
                       name: toast.kind === "error" ? "alert" : toast.kind === "ok" ? "check" : "info" }
                Text { id: msg; x: 46; width: parent.width - 46 - 44; anchors.verticalCenter: parent.verticalCenter
                       text: toast.text; wrapMode: Text.WordWrap; color: Theme.text; font.family: Theme.body; font.pixelSize: 13 }
                IconBtn { anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                          size: 30; icon: "close"; tip: "Dismiss"; onClicked: toasts.remove(toast.index) }
            }
        }
    }
    property bool closeAnyway: false
    onClosing: (close) => {
        if (win.running && !win.closeAnyway) { close.accepted = false; quitDialog.open() }
    }
    ModalDialog {
        id: quitDialog
        title: "The game is still running"
        message: "You can keep playing without the launcher: your progress is still saved into your career when the game closes. Or stop the game now (it saves first)."
        confirmText: "Keep playing"; confirmKind: "primary"
        altText: "Stop the game"
        onConfirmed: { win.closeAnyway = true; win.close() }
        onAlt: { backend.stop(); win.closeAnyway = true; closeTimer.start() }
    }
    Timer { id: closeTimer; interval: 400; repeat: true; onTriggered: if (!win.running) win.close() }
    ModalDialog { id: crashDialog; objectName: "crashDialog"; title: "The game stopped"; confirmText: "Open logs"; showCancel: true; onConfirmed: win.page = "logs" }

    // ------------------------------------------------------------------ keyboard
    Shortcut { sequence: "Ctrl+1"; onActivated: win.page = "home" }
    Shortcut { sequence: "Ctrl+2"; onActivated: win.page = "careers" }
    Shortcut { sequence: "Ctrl+3"; onActivated: win.page = "settings" }
    Shortcut { sequence: "Ctrl+4"; onActivated: win.page = "events" }
    Shortcut { sequence: "Ctrl+5"; onActivated: win.page = "server" }
    Shortcut { sequence: "Ctrl+6"; onActivated: win.page = "performance" }
    Shortcut { sequence: "Ctrl+7"; onActivated: win.page = "logs" }
    Shortcut { sequence: "Ctrl+8"; onActivated: win.page = "help" }
    Shortcut { sequence: "F1"; onActivated: win.page = "help" }
    Shortcut { sequence: "F5"; onActivated: backend.refresh() }

    // ------------------------------------------------------------------ resizing the frameless window
    component Edge: MouseArea {
        property int edges
        hoverEnabled: true
        z: 950
        onPressed: win.startSystemResize(edges)
    }
    Edge { edges: Qt.LeftEdge; width: 5; height: parent.height; cursorShape: Qt.SizeHorCursor; visible: !win.maximized }
    Edge { edges: Qt.RightEdge; x: parent.width - 5; width: 5; height: parent.height; cursorShape: Qt.SizeHorCursor; visible: !win.maximized }
    Edge { edges: Qt.BottomEdge; y: parent.height - 5; width: parent.width; height: 5; cursorShape: Qt.SizeVerCursor; visible: !win.maximized }
    Edge { edges: Qt.TopEdge; width: parent.width; height: 4; cursorShape: Qt.SizeVerCursor; visible: !win.maximized }
    Edge { edges: Qt.RightEdge | Qt.BottomEdge; x: parent.width - 12; y: parent.height - 12; width: 12; height: 12; cursorShape: Qt.SizeFDiagCursor; visible: !win.maximized }
    Edge { edges: Qt.LeftEdge | Qt.BottomEdge; y: parent.height - 12; width: 12; height: 12; cursorShape: Qt.SizeBDiagCursor; visible: !win.maximized }
}
