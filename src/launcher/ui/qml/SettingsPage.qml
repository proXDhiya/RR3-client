import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic as C

// Settings: edits a draft; the save bar appears when it differs from what is saved.
Item {
    id: page
    readonly property var st: backend.state || ({})
    property var draft: ({})
    property string savedJson: ""                  // the settings as saved, as text
    readonly property bool dirty: savedJson !== "" && JSON.stringify(draft) !== savedJson
    readonly property real pad: width < 760 ? 20 : 32
    // window size: "Match my screen", the usual 16:9 sizes that fit on this screen, or a custom size
    readonly property int screenW: Screen.width
    readonly property int screenH: Screen.height
    readonly property var presets: [[1280, 720, "HD"], [1600, 900, "HD+"], [1920, 1080, "Full HD"], [2560, 1440, "QHD"], [3840, 2160, "4K"]]
    readonly property var sizeChoices: [{ value: "screen", label: "Match my screen (" + screenW + " × " + screenH + ")" }]
        .concat(presets.filter(p => p[0] <= screenW && p[1] <= screenH && !(p[0] === screenW && p[1] === screenH))
                       .map(p => ({ value: p[0] + "x" + p[1], label: p[0] + " × " + p[1] + "  ·  " + p[2] })))
        .concat([{ value: "custom", label: "Custom size…" }])
    property bool customSize: false
    property bool customOk: true
    readonly property string sizeValue: {
        if (customSize) return "custom"
        const w = draft.width, h = draft.height
        if (w === screenW && h === screenH) return "screen"
        return sizeChoices.some(c => c.value === w + "x" + h) ? w + "x" + h : "custom"
    }
    function resetDraft(d) { customSize = false; customOk = true; draft = d }      // custom boxes reopen only if needed
    function pickSize(v) {
        if (v === "custom") { customSize = true; customW.text = String(draft.width || ""); customH.text = String(draft.height || ""); customOk = true; return }
        customSize = false
        const d = Object.assign({}, draft)
        if (v === "screen") { d.width = screenW; d.height = screenH }
        else { const p = v.split("x"); d.width = +p[0]; d.height = +p[1] }
        draft = d
    }
    function customChanged() {
        const w = parseInt(customW.text), h = parseInt(customH.text)
        customOk = w >= 640 && w <= 7680 && h >= 360 && h <= 4320
        if (customOk && (w !== draft.width || h !== draft.height)) { const d = Object.assign({}, draft); d.width = w; d.height = h; draft = d }
    }
    onDraftChanged: if (!customSize && sizeValue === "custom") { customSize = true; customW.text = String(draft.width); customH.text = String(draft.height) }

    // keep the draft in step with the saved settings, unless the user is in the middle of editing
    function sync() {
        const saved = (backend.state || {}).settings || {}
        if (savedJson === "" || JSON.stringify(draft) === savedJson) resetDraft(Object.assign({}, saved))
        savedJson = JSON.stringify(saved)
    }
    Connections { target: backend; function onStateChanged() { page.sync() } }
    Component.onCompleted: sync()
    function set(k, v) { if (draft[k] === v) return; const d = Object.assign({}, draft); d[k] = v; draft = d }
    function save() { if (backend.saveSettings(draft)) win.toast("ok", "Settings saved." + (st.running ? " Restart the game to apply them." : "")) }
    Shortcut { sequence: "Ctrl+S"; enabled: page.visible && page.dirty; onActivated: page.save() }
    Binding { target: win; property: "bottomInset"; value: page.dirty && page.visible ? 84 : 0 }   // notifications sit above the save bar
    function applyAppearance(v) {                  // the launcher's own look applies at once, no Save needed
        set("appearance", v)
        const s = JSON.parse(savedJson || "{}"); s.appearance = v
        backend.saveSettings(s)
    }

    objectName: "settingsPage"
    PageHeader {
        id: header
        x: page.pad; y: 28; width: page.width - 2 * page.pad
        bleed: page.pad
        scrolled: scroller.contentY > 2
        title: "Settings"; subtitle: "Applied the next time the game starts."
        Btn { text: "Restore defaults"; icon: "refresh"; kind: "ghost"; tip: "Back to the launcher's default settings (not saved until you press Save)"
              onClicked: page.resetDraft(Object.assign({}, page.st.defaults)) }
    }
    Flickable {
        WheelScroll {}
        id: scroller
        objectName: "settingsScroll"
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
                icon: "display"; title: "Appearance"; subtitle: "How this launcher looks"
                SettingRow {
                    label: "Theme"; hint: "Applies right away. System follows your desktop's light or dark setting."
                    Segmented { anchors.verticalCenter: parent.verticalCenter
                        model: [{ value: "system", label: "System" }, { value: "dark", label: "Dark" }, { value: "light", label: "Light" }]
                        value: page.draft.appearance; onPicked: (v) => page.applyAppearance(v) }
                }
            }

            Section {
                icon: "gauge"; title: "Performance"; subtitle: "How fast the game runs"
                SettingRow {
                    label: "Frame rate cap"; hint: "Races hold 120+ fps on this PC. Unlimited stops at 1000."
                    Segmented { anchors.verticalCenter: parent.verticalCenter
                        model: [{ value: 30, label: "30" }, { value: 60, label: "60" }, { value: 120, label: "120" }, { value: 144, label: "144" }, { value: 0, label: "Unlimited" }]
                        value: page.draft.fps_cap; onPicked: (v) => page.set("fps_cap", v) }
                }
                SettingRow {
                    label: "Render scale"
                    hint: "Sharper: the game draws at 1.5 or 2 times the window size and the picture is filtered down. Smooth edges, for a strong graphics card. Faster: the game draws at 67% (Quality), 59% (Balanced) or 50% (Performance) of the size and AMD FSR 1 enlarges and sharpens it. That helps only when the graphics card is the limit, at 4K for example. DLSS is not possible: it needs motion vectors this game does not make."
                    Segmented { anchors.verticalCenter: parent.verticalCenter
                        model: [{ value: "ss2", label: "Sharper 2x" }, { value: "ss15", label: "1.5x" },
                                { value: "off", label: "Native" }, { value: "quality", label: "Quality" },
                                { value: "balanced", label: "Balanced" }, { value: "performance", label: "Performance" }]
                        value: page.draft.upscale || "off"; onPicked: (v) => page.set("upscale", v) }
                }
                SettingRow {
                    label: "VSync"; hint: "Sync to your monitor. Smooth, but caps at its refresh rate."
                    Toggle { anchors.verticalCenter: parent.verticalCenter; checked: !!page.draft.vsync; onToggled: (c) => page.set("vsync", c) }
                }
                SettingRow {
                    label: "FPS in window title"; hint: "Shows the current frame rate while you play."
                    Toggle { anchors.verticalCenter: parent.verticalCenter; checked: !!page.draft.fps_in_title; onToggled: (c) => page.set("fps_in_title", c) }
                }
            }

            Section {
                icon: "sparkle"; title: "Graphics"; subtitle: "The game's own quality profiles"
                Grid {
                    id: qgrid
                    width: parent.width
                    columns: width >= 820 ? 4 : width >= 420 ? 2 : 1
                    columnSpacing: 12; rowSpacing: 12
                    Repeater {
                        model: [{ v: "low", t: "Low", d: "Reduced detail and textures, no shadows. For weak GPUs." },
                                { v: "medium", t: "Medium", d: "The game's mid-range phone profile." },
                                { v: "high", t: "High", d: "The high-end phone profile. Balanced and sharp." },
                                { v: "ultra", t: "Ultra", d: "Everything: 4x anti-aliasing, HDR, real-time car shadows, reflections, ambient occlusion." }]
                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool on: page.draft.quality === modelData.v
                            width: (qgrid.width - (qgrid.columns - 1) * 12) / qgrid.columns; height: qgrid.columns === 1 ? 92 : 132; radius: Theme.radius
                            color: on ? Theme.accentSoft : qa.containsMouse ? Theme.cardHover : Theme.bg2
                            border.width: on ? 2 : 1
                            border.color: on ? Theme.accent : qa.containsMouse ? Theme.lineHi : Theme.line
                            Behavior on color { enabled: !Theme.switching; ColorAnimation { duration: Theme.fast } }
                            Column {
                                x: 14; y: 14; width: parent.width - 28; spacing: 6
                                Row { spacing: 8
                                    Text { text: modelData.t; color: on ? Theme.accentText : Theme.text; font.family: Theme.display; font.pixelSize: 16; font.weight: Font.Bold }
                                    Icon { visible: on; name: "check"; size: 15; color: Theme.accentText; anchors.verticalCenter: parent.verticalCenter } }
                                Text { text: modelData.d; color: Theme.muted; font.family: Theme.body; font.pixelSize: 12; width: parent.width; wrapMode: Text.WordWrap }
                            }
                            MouseArea { id: qa; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.set("quality", modelData.v) }
                        }
                    }
                }
            }

            Section {
                icon: "sparkle"; title: "Anti-aliasing"; subtitle: "Smooth edges"
                SettingRow {
                    label: "MSAA"; hint: "4x multisample anti-aliasing, used by the Ultra profile. Off is faster on a weak graphics card."
                    Toggle { objectName: "msaaToggle"; anchors.verticalCenter: parent.verticalCenter; checked: page.draft.msaa !== false; onToggled: (c) => page.set("msaa", c) }
                }
            }

            Section {
                icon: "display"; title: "Display"; subtitle: "How the game window opens"
                SettingRow {
                    label: "Display mode"; hint: "Fullscreen uses your screen's resolution. F11 switches while playing."
                    Segmented { anchors.verticalCenter: parent.verticalCenter
                        model: [{ value: false, label: "Window" }, { value: true, label: "Fullscreen" }]
                        value: !!page.draft.fullscreen; onPicked: (v) => page.set("fullscreen", v) }
                }
                SettingRow {
                    label: "Window size"
                    hint: page.draft.fullscreen ? "Not used in fullscreen." : "Size of the game window. You can also resize it while playing."
                    controlH: sizeCol.height
                    opacity: page.draft.fullscreen ? 0.45 : 1
                    enabled: !page.draft.fullscreen
                    Column {
                        id: sizeCol
                        width: parent.width; spacing: 10
                        SelectBox {
                            width: Math.min(parent.width, 300)
                            model: page.sizeChoices
                            value: page.sizeValue
                            onPicked: (v) => page.pickSize(v)
                        }
                        Row {
                            visible: page.customSize
                            spacing: 10
                            Field { id: customW; width: 110; numeric: true; suffix: "px"; placeholder: "Width"; invalid: !page.customOk
                                    onEdited: page.customChanged() }
                            Text { text: "×"; color: Theme.muted; font.pixelSize: 15; height: 38; verticalAlignment: Text.AlignVCenter }
                            Field { id: customH; width: 110; numeric: true; suffix: "px"; placeholder: "Height"; invalid: !page.customOk
                                    onEdited: page.customChanged() }
                        }
                        Text {
                            visible: page.customSize
                            text: page.customOk ? "Any size from 640 × 360 up to 7680 × 4320." : "Use a size from 640 × 360 up to 7680 × 4320."
                            color: page.customOk ? Theme.dim : Theme.red; font.family: Theme.body; font.pixelSize: 12
                        }
                    }
                }
            }

            Section {
                icon: "volume"; title: "Audio"; subtitle: "Game sound"
                SettingRow {
                    label: "Volume"
                    Row { anchors.verticalCenter: parent.verticalCenter; spacing: 14; width: parent.width
                        SliderBar { width: Math.min(300, parent.width - 70); value: page.draft.volume || 0; onMoved: (v) => page.set("volume", v); anchors.verticalCenter: parent.verticalCenter }
                        Text { text: (page.draft.volume || 0) + "%"; color: Theme.text; font.family: Theme.mono; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter } }
                }
                SettingRow {
                    label: "Mute"
                    Toggle { anchors.verticalCenter: parent.verticalCenter; checked: !!page.draft.muted; onToggled: (c) => page.set("muted", c) }
                }
            }

            Section {
                icon: "logs"; title: "Logs"; subtitle: "What each play session records"
                SettingRow {
                    label: "Log detail"; hint: "Debug is only useful when something goes wrong."
                    Segmented { anchors.verticalCenter: parent.verticalCenter
                        model: [{ value: "DEBUG", label: "Debug" }, { value: "INFO", label: "Normal" }, { value: "WARNING", label: "Warnings" }, { value: "ERROR", label: "Errors" }]
                        value: page.draft.log_level; onPicked: (v) => page.set("log_level", v) }
                }
                SettingRow {
                    label: "Keep sessions"; hint: "Older session logs are deleted automatically."
                    Segmented { anchors.verticalCenter: parent.verticalCenter
                        model: [{ value: 10, label: "10" }, { value: 30, label: "30" }, { value: 100, label: "100" }]
                        value: page.draft.keep_sessions; onPicked: (v) => page.set("keep_sessions", v) }
                }
            }

            Section {
                id: controls
                objectName: "controlsSection"
                icon: "gamepad"; title: "Controls"; subtitle: "Keyboard and gamepad in the game"
                readonly property var keyboard: [["Left and Right, or A and D", "Steer"], ["Up or W", "Throttle"], ["Down or S", "Brake"],
                    ["Arrow keys", "Move in menus"], ["Enter", "Confirm"], ["Backspace", "Back"], ["Space, Tab", "Gamepad X, Y"],
                    ["Q, E", "Left and right bumpers"], ["P", "Pause"], ["Esc", "The phone's back button"],
                    ["Mouse", "Touch the screen"], ["F11", "Fullscreen on or off"]]
                readonly property var gamepad: [["Left stick", "Steer"], ["Right trigger", "Throttle"], ["Left trigger", "Brake"],
                    ["D-pad", "Move in menus"], ["A", "Confirm"], ["B", "Back"], ["X, Y", "X, Y"], ["Bumpers", "Left and right bumpers"],
                    ["Start", "Pause"], ["Back", "Select"]]
                Repeater {
                    model: [{ t: "Keyboard", rows: controls.keyboard }, { t: "Gamepad", rows: controls.gamepad }]
                    delegate: Column {
                        required property var modelData
                        width: parent.width; spacing: 6
                        Text { text: modelData.t; color: Theme.text; font.family: Theme.body; font.pixelSize: 14; font.weight: Font.Medium }
                        Repeater {
                            model: modelData.rows
                            delegate: Row {
                                required property var modelData
                                width: parent.width; spacing: 12
                                Text { width: Math.min(260, parent.width * 0.45); text: modelData[0]; color: Theme.text; font.family: Theme.mono; font.pixelSize: 13; wrapMode: Text.WordWrap }
                                Text { width: parent.width - Math.min(260, parent.width * 0.45) - 12; text: modelData[1]; color: Theme.muted; font.family: Theme.body; font.pixelSize: 13; wrapMode: Text.WordWrap }
                            }
                        }
                    }
                }
                Text { width: parent.width; wrapMode: Text.WordWrap; color: Theme.dim; font.family: Theme.body; font.pixelSize: 12
                       text: "Gamepads your system knows are detected automatically, also when plugged in while playing. In text fields the keyboard types and Ctrl+V pastes." }
            }

            Section {
                icon: "box"; title: "Game files"; subtitle: "Your APK and the game's downloaded data"
                SettingRow {
                    label: "APK"; hint: page.st.apk || "not installed"
                    Chip { anchors.verticalCenter: parent.verticalCenter; text: page.st.libs ? "INSTALLED" : "MISSING"; tint: page.st.libs ? Theme.green : Theme.amber }
                }
                SettingRow {
                    label: "Game data"; hint: page.st.dataBytes > 0 ? Theme.fmtSize(page.st.dataBytes) + " of cars, tracks and audio" : page.st.dataReady ? "Installed (measuring the size)" : "Copy Android/data/com.ea.games.r3_row from a phone"
                    controlH: filesFlow.height
                    Flow { id: filesFlow; width: parent.width; spacing: 10
                        Btn { text: "Import from .zip"; icon: "download"; small: true; available: !page.st.running && backend.busy === ""
                              tip: (page.st.running ? "Close the game first. " : "") + "A zip of Android/data/com.ea.games.r3_row from a phone"
                              onClicked: backend.importGameData("zip") }
                        Btn { text: "Import from folder"; icon: "folder"; small: true; available: !page.st.running && backend.busy === ""
                              tip: (page.st.running ? "Close the game first. " : "") + "The folder com.ea.games.r3_row copied from a phone"
                              onClicked: backend.importGameData("folder") }
                        Btn { text: "Open data folder"; icon: "folder"; small: true; kind: "ghost"; onClicked: backend.openFolder("data", "") } }
                }
            }
        }
    }

    // ---------------------------------------------------------------- floating save bar
    Rectangle {
        id: bar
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
            Btn { text: "Revert"; kind: "ghost"; onClicked: page.resetDraft(JSON.parse(page.savedJson)) }
            Btn { text: "Save changes"; icon: "check"; kind: "primary"; tip: "Ctrl+S"; onClicked: page.save() }
        }
    }
}
