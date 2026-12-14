import QtQuick
import QtQuick.Controls.Basic as C

// Careers: each career is a separate save game. The active one is used when you press Play.
// Left: the careers. Right: the selected career, its backups (restore points) and actions.
// Narrow windows show the list above the details.
Item {
    id: page
    readonly property var list: backend.careers || []
    readonly property bool running: !!(backend.state || {}).running
    readonly property bool locked: running || backend.busy !== ""
    readonly property string lockReason: running ? "Close the game first." : backend.busy !== "" ? "Please wait…" : ""
    readonly property real pad: width < 760 ? 20 : 32
    readonly property bool twoPane: width >= 920
    property string selId: ""
    readonly property var sel: { for (const c of list) if (c.id === selId) return c; return list.length ? list[0] : null }
    property var backups: []
    property bool editing: false
    property bool editingDriver: false
    property var pendingBackup: null

    property var files: []
    property string tab: "overview"                // overview | backups | files
    property string dir: ""                        // the folder shown in the Files tab ("" is the top)
    // what is in that folder: the folders first, then the files, each by name
    readonly property var listing: {
        const prefix = dir === "" ? "" : dir + "/"
        const folders = {}, out = []
        for (const f of files) {
            if (!f.shown.startsWith(prefix)) continue
            const rest = f.shown.slice(prefix.length), cut = rest.indexOf("/")
            if (cut < 0) { out.push({ folder: false, name: rest, file: f, size: f.size }); continue }
            const name = rest.slice(0, cut)
            const e = folders[name] || (folders[name] = { folder: true, name: name, count: 0, size: 0 })
            e.count++; e.size += f.size
        }
        const byName = (a, b) => a.name.localeCompare(b.name)
        return Object.values(folders).sort(byName).concat(out.sort(byName))
    }
    function openDir(path) { dir = path }
    function upDir() { dir = dir.indexOf("/") < 0 ? "" : dir.slice(0, dir.lastIndexOf("/")) }
    function reloadBackups() { backups = sel ? backend.careerBackups(sel.id) : []; files = sel ? backend.careerFiles(sel.id) : [] }
    objectName: "careersPage"
    function openFileNamed(name) { const f = files.find(x => x.name === name); if (f) openFile(f) }
    function openFile(f) {
        const r = backend.careerFile(sel.id, f.path)
        viewer.title = f.name; viewer.subtitle = sel.name + "  ·  " + f.shown + "  ·  " + Theme.fmtSize(f.size)
        viewer.kind = r.kind; viewer.note = r.note; viewer.text = r.text
        viewer.open()
    }
    onSelChanged: { editing = false; editingDriver = false; dir = ""; reloadBackups() }
    Connections {
        target: backend
        function onCareersChanged() { page.reloadBackups() }
        function onSelectCareer(id) { page.selId = id }            // a career was just created: show it
    }
    function kindLabel(k) { return k === "manual" ? "Manual backup" : k === "after-play" ? "After playing" : k === "before-restore" ? "Before a restore" : "Backup" }
    function kindIcon(k) { return k === "manual" ? "archive" : k === "after-play" ? "flag" : "refresh" }

    PageHeader {
        id: header
        x: page.pad; y: 28; width: page.width - 2 * page.pad
        bleed: page.pad
        scrolled: page.twoPane ? (listView.contentY > 2 || wideScroll.contentY > 2) : narrowScroll.contentY > 2
        title: "Careers"
        subtitle: "Each career is a separate save game. The active one is used when you press Play."
        Btn { text: "Import"; icon: "upload"; available: !page.locked; tip: "Add a career from an exported .zip"; onClicked: backend.importCareer() }
        Btn { objectName: "newCareerBtn"; text: "New career"; icon: "plus"; kind: "primary"; available: !page.locked; tip: page.lockReason
              onClicked: { dlg.mode = "new"; dlg.title = "Start a new career"
                           dlg.message = "Real Racing 3 from zero. It plays offline: you can connect it to a server later. Your current career is saved first and stays in the list."
                           dlg.withName = true; dlg.withNotes = true; dlg.name = "New Career"; dlg.notes = ""
                           dlg.confirmText = "Create and use"; dlg.confirmKind = "primary"; dlg.open() } }
    }

    // ---------------------------------------------------------------- one row of the list
    component CareerRow: Rectangle {
        id: row
        required property var career
        readonly property bool selected: page.sel && page.sel.id === career.id
        height: 74; radius: Theme.radiusSm
        color: selected ? Theme.cardHi : rowHover.hovered ? Theme.alpha(Theme.cardHi, 0.55) : "transparent"
        border.color: selected ? Theme.lineHi : "transparent"
        Rectangle { visible: row.selected; width: 3; height: 34; radius: 2; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
        Column {
            x: 16; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 32; spacing: 6
            Item {
                width: parent.width; height: 22
                Text { text: row.career.name; color: Theme.text; font.family: Theme.display; font.pixelSize: 16; font.weight: Font.Bold
                       width: parent.width - (activeChip.visible ? activeChip.width + 8 : 0); elide: Text.ElideRight; anchors.verticalCenter: parent.verticalCenter }
                Chip { id: activeChip; visible: row.career.active; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                       text: page.running ? "IN GAME" : "ACTIVE"; tint: page.running ? Theme.green : Theme.accentText; pulse: page.running }
            }
            Text {
                text: row.career.playingNow ? "Playing now  ·  " + Theme.fmtDur(row.career.playSeconds) + " before this session"
                     : row.career.lastPlayed ? "Played " + Theme.ago(row.career.lastPlayed) + "  ·  " + Theme.fmtDur(row.career.playSeconds) + " in total"
                     : "Not played yet"
                color: Theme.muted; font.family: Theme.body; font.pixelSize: 13; width: parent.width; elide: Text.ElideRight
            }
        }
        HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: page.selId = row.career.id }
    }

    // ---------------------------------------------------------------- the selected career
    component Detail: Column {
        id: det
        readonly property var c: page.sel
        spacing: 18
        visible: !!c

        Card {                                           // name, status, notes, facts, main action
            width: det.width
            height: headCol.implicitHeight + 40
            Column {
                id: headCol
                width: parent.width; spacing: 14
                Item {
                    width: parent.width; height: 32
                    visible: !page.editing
                    Text { text: det.c ? det.c.name : ""; color: Theme.text; font.family: Theme.display; font.pixelSize: 26; font.weight: Font.Bold
                           width: parent.width - 48; elide: Text.ElideRight; anchors.verticalCenter: parent.verticalCenter }
                    IconBtn { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "edit"; tip: "Rename / notes"
                              onClicked: { nameEdit.text = det.c.name; notesEdit.text = det.c.notes || ""; page.editing = true; Qt.callLater(nameEdit.focusField) } }
                }
                Column {
                    visible: page.editing
                    width: parent.width; spacing: 10
                    Field { id: nameEdit; width: parent.width; placeholder: "Career name"; onAccepted: saveEdit.clicked() }
                    Field { id: notesEdit; width: parent.width; multiline: true; placeholder: "Notes (optional)" }
                    Row { spacing: 10
                        Btn { id: saveEdit; text: "Save"; kind: "primary"; small: true
                              onClicked: { backend.renameCareer(det.c.id, nameEdit.text, notesEdit.text); page.editing = false } }
                        Btn { text: "Cancel"; kind: "ghost"; small: true; onClicked: page.editing = false } }
                }
                Row {
                    visible: !page.editing
                    spacing: 10
                    Chip { visible: !!det.c && det.c.active; text: page.running ? "IN GAME" : "ACTIVE"; tint: page.running ? Theme.green : Theme.accentText; pulse: page.running
                           anchors.verticalCenter: parent.verticalCenter }
                    Text { text: !det.c ? "" : det.c.active ? (page.running ? "You are playing this career right now." : "Used when you press Play.")
                                                            : "Not in use. Choose Use this career to race with it."
                           color: Theme.muted; font.family: Theme.body; font.pixelSize: 14; anchors.verticalCenter: parent.verticalCenter }
                }
                Text { visible: !page.editing; width: parent.width; wrapMode: Text.WordWrap
                       text: det.c && det.c.notes ? det.c.notes : "No notes."; color: det.c && det.c.notes ? Theme.text : Theme.dim
                       font.family: Theme.body; font.pixelSize: 14 }
                Flow {
                    width: parent.width; spacing: 10
                    Repeater {
                        model: det.c ? [{ k: "Last played", v: det.c.playingNow ? "now" : det.c.lastPlayed ? Theme.ago(det.c.lastPlayed) : "never" },
                                        { k: "Play time", v: Theme.fmtDur(det.c.playSeconds) },
                                        { k: "Sessions", v: String(det.c.sessions) },
                                        { k: "Backups", v: String(det.c.backups) },
                                        { k: "Created", v: (det.c.created || "").slice(0, 10) },
                                        { k: "Size", v: Theme.fmtSize(det.c.size) }] : []
                        delegate: Rectangle {
                            required property var modelData
                            width: Math.max(120, factCol.implicitWidth + 28); height: 58; radius: Theme.radiusSm
                            color: Theme.bg2; border.color: Theme.line
                            Column { id: factCol; x: 14; anchors.verticalCenter: parent.verticalCenter; spacing: 3
                                Text { text: modelData.k.toUpperCase(); color: Theme.muted; font.family: Theme.body; font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 1 }
                                Text { text: modelData.v; color: Theme.text; font.family: Theme.body; font.pixelSize: 15; font.weight: Font.DemiBold } }
                        }
                    }
                }
                Flow {
                    visible: !page.editing
                    width: parent.width; spacing: 10
                    Btn { visible: !!det.c && !det.c.active; text: "Use this career"; icon: "check"; kind: "primary"; available: !page.locked
                          tip: page.lockReason; onClicked: backend.useCareer(det.c.id) }
                    Btn { visible: !!det.c && !det.c.active; text: "Use and play"; icon: "play"; available: !page.locked
                          tip: page.lockReason; onClicked: backend.useAndPlay(det.c.id) }
                    Btn { visible: !!det.c && det.c.active && !page.running; text: "Play"; icon: "play"; kind: "primary"; available: backend.busy === ""
                          onClicked: backend.play() }
                    Btn { text: "Duplicate"; icon: "copy"; kind: "ghost"; available: !page.locked; tip: page.lockReason || "A separate copy you can play without touching this one"
                          onClicked: backend.duplicateCareer(det.c.id) }
                    Btn { text: "Export"; icon: "download"; kind: "ghost"; available: backend.busy === ""; tip: "Save as a .zip you can import later or on another PC"
                          onClicked: backend.exportCareer(det.c.id) }
                    Btn { objectName: "deleteCareerBtn"; text: "Delete"; icon: "trash"; kind: "danger"; available: !page.locked && !!det.c && !det.c.active
                          tip: det.c && det.c.active ? "Use another career first: this one is active" : page.lockReason
                          onClicked: { dlg.mode = "delete"; dlg.title = "Delete '" + det.c.name + "'?"
                                       dlg.message = "This career and its " + det.c.backups + " backup(s) are removed for good. Export it first if you might want it back."
                                       dlg.withName = false; dlg.withNotes = false; dlg.confirmText = "Delete"; dlg.confirmKind = "danger"; dlg.open() } }
                }
            }
        }

        Segmented {                                      // one part at a time: nothing to scroll past
            objectName: "careerTabs"
            model: [{ value: "overview", label: "Overview" },
                    { value: "backups", label: "Backups  " + page.backups.length },
                    { value: "files", label: "Files  " + page.files.length }]
            value: page.tab; onPicked: (v) => page.tab = v
        }

        Card {                                           // the server: offline, or connected and signed in
            visible: page.tab === "overview"
            width: det.width
            height: srvCol.implicitHeight + 40
            Column {
                id: srvCol
                objectName: "serverCard"
                width: parent.width; spacing: 14
                readonly property bool online: !!det.c && !!det.c.server
                CardHead { icon: "globe"; title: "Server"; width: parent.width }
                Text { visible: !srvCol.online; width: parent.width; wrapMode: Text.WordWrap
                       text: "This career plays offline. Connect it to a server to keep its save there, play the server's events and race online."
                       color: Theme.muted; font.family: Theme.body; font.pixelSize: 14 }
                Column {
                    visible: srvCol.online
                    width: parent.width; spacing: 6
                    Text { text: det.c ? det.c.server : ""; color: Theme.text; font.family: Theme.mono; font.pixelSize: 15; width: parent.width; elide: Text.ElideMiddle }
                    Text { width: parent.width; wrapMode: Text.WordWrap; font.family: Theme.body; font.pixelSize: 14
                           text: !det.c ? "" : det.c.signedIn ? "Signed in as " + (det.c.account || det.c.id) + "."
                                                              : "Not signed in: the game plays offline until you sign in."
                           color: det.c && det.c.signedIn ? Theme.green : Theme.muted }
                    Text { visible: !!det.c && det.c.signedIn && (backend.state || {}).tokensInKeyring === false
                           objectName: "noKeyringNote"
                           width: parent.width; wrapMode: Text.WordWrap; color: Theme.amber; font.family: Theme.body; font.pixelSize: 13
                           text: "This desktop has no keyring: the sign-in is kept in a file only you can read." }
                }
                    Rectangle {                         // the sign-in waiting for the player's browser, or for a code
                        readonly property string code: ((backend.state || {}).signInCode) || ""
                        readonly property bool waiting: !!(backend.state || {}).signInWaiting
                        visible: code !== "" || waiting
                        width: parent.width; height: 74; radius: Theme.radius
                        color: Theme.accentSoft; border.color: Theme.accent
                        Column {
                            x: 16; anchors.verticalCenter: parent.verticalCenter; spacing: 4
                            width: parent.width - 32 - signInActions.width
                            Text { text: parent.parent.waiting ? "Sign in on the page that opened in your browser." : "Confirm the sign-in in your browser with this code:"
                                   color: Theme.text; font.family: Theme.body; font.pixelSize: 13; width: parent.width; elide: Text.ElideRight }
                            Text { visible: !parent.parent.waiting; text: parent.parent.code; color: Theme.accentText; font.family: Theme.mono; font.pixelSize: 22; font.weight: Font.Bold; font.letterSpacing: 3 }
                            Text { visible: parent.parent.waiting; text: "The launcher waits up to 5 minutes."; color: Theme.muted; font.family: Theme.body; font.pixelSize: 12 }
                        }
                        Row {
                            id: signInActions
                            anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 8
                            Btn { visible: parent.parent.waiting; text: "Use a code instead"; icon: "key"; small: true; kind: "ghost"
                                  tip: "No browser on this PC: confirm the sign-in from another device"; onClicked: backend.signInWithCode() }
                            Btn { visible: !parent.parent.waiting; text: "Open the page"; icon: "globe"; small: true; onClicked: Qt.openUrlExternally((backend.state || {}).signInUrl) }
                            Btn { text: "Cancel"; small: true; kind: "ghost"; onClicked: backend.cancelSignIn() }
                        }
                    }
                Flow {
                    width: parent.width; spacing: 10
                    Btn { visible: !srvCol.online; objectName: "connectBtn"; text: "Connect to a server"; icon: "globe"; kind: "primary"
                          available: !page.locked; tip: page.lockReason
                          onClicked: { connectDlg.server = ""; connectDlg.check = null; connectDlg.checking = false; connectDlg.open() } }
                    Btn { visible: srvCol.online && !!det.c && !det.c.signedIn; text: "Sign in"; icon: "account"; kind: "primary"
                          available: backend.busy === ""; tip: det.c ? det.c.server : ""
                          onClicked: backend.signIn(det.c.id, keepSignedIn.checked) }
                    Row {
                        visible: srvCol.online && !!det.c && !det.c.signedIn
                        spacing: 8; height: 34
                        Toggle { id: keepSignedIn; checked: true; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: "Keep me signed in"; color: Theme.muted; font.family: Theme.body; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter }
                    }
                    Btn { visible: srvCol.online && !!det.c && det.c.signedIn; text: "Sign out"; icon: "account"; kind: "ghost"
                          available: backend.busy === ""; onClicked: backend.signOut(det.c.id) }
                    Btn { visible: srvCol.online; objectName: "disconnectBtn"; text: "Disconnect (play offline)"; icon: "x"; kind: "ghost"; available: !page.locked
                          tip: page.lockReason || "The career plays offline again. Its saves are kept."
                          onClicked: { dlg.mode = "disconnect"; dlg.title = "Play '" + det.c.name + "' offline?"
                                       dlg.message = "The career leaves " + det.c.server + " and plays offline. Its saves stay on this PC, and the server keeps its own copy."
                                       dlg.withName = false; dlg.withNotes = false; dlg.confirmText = "Disconnect"; dlg.confirmKind = "primary"; dlg.open() } }
                }
            }
        }

        Card {                                           // the driver: name and picture the game shows
            visible: page.tab === "overview"
            width: det.width
            height: drvCol.implicitHeight + 40
            Column {
                id: drvCol
                width: parent.width; spacing: 14
                CardHead { icon: "flag"; title: "Driver"; width: parent.width }
                Item {
                    width: parent.width; height: Math.max(72, drvInfo.implicitHeight)
                    Rectangle {                          // picture, or the initials
                        id: pic
                        width: 72; height: 72; radius: Theme.radius; color: Theme.accentSoft; clip: true
                        Image { anchors.fill: parent; source: det.c ? det.c.driverPicture : ""; fillMode: Image.PreserveAspectCrop
                                visible: source != ""; asynchronous: true; smooth: true; mipmap: true }
                        Text { anchors.centerIn: parent; visible: !det.c || !det.c.driverPicture
                               text: det.c && det.c.driverName ? det.c.driverName.trim().split(/\s+/).map(w => w[0]).join("").slice(0, 2).toUpperCase() : "?"
                               color: Theme.accentText; font.family: Theme.display; font.pixelSize: 24; font.weight: Font.Bold }
                        Rectangle { anchors.fill: parent; radius: parent.radius; color: "transparent"; border.color: Theme.line }
                    }
                    Column {
                        id: drvInfo
                        anchors.left: pic.right; anchors.leftMargin: 16; anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter; spacing: 6
                        Text { visible: !page.editingDriver; width: parent.width; elide: Text.ElideRight
                               text: det.c && det.c.driverName ? det.c.driverName : "Guest"
                               color: det.c && det.c.driverName ? Theme.text : Theme.muted
                               font.family: Theme.display; font.pixelSize: 20; font.weight: Font.Bold }
                        Text { visible: !page.editingDriver; width: parent.width; wrapMode: Text.WordWrap
                               text: det.c && det.c.driverName ? "The name and picture the game shows for this career."
                                                               : "No name yet: the game shows Guest. Give the driver a name and a picture."
                               color: Theme.muted; font.family: Theme.body; font.pixelSize: 13 }
                        Row {
                            visible: page.editingDriver
                            width: parent.width; spacing: 10
                            Field { id: driverEdit; width: Math.min(260, parent.width - 190); placeholder: "Driver name (up to 24 letters)"
                                    onAccepted: saveDriver.clicked() }
                            Btn { id: saveDriver; text: "Save"; kind: "primary"; small: true; anchors.verticalCenter: parent.verticalCenter
                                  onClicked: { backend.setDriverName(det.c.id, driverEdit.text); page.editingDriver = false } }
                            Btn { text: "Cancel"; kind: "ghost"; small: true; anchors.verticalCenter: parent.verticalCenter
                                  onClicked: page.editingDriver = false }
                        }
                    }
                }
                Flow {
                    visible: !page.editingDriver
                    width: parent.width; spacing: 10
                    Btn { text: det.c && det.c.driverName ? "Change name" : "Set a name"; icon: "edit"; small: true; available: !page.locked; tip: page.lockReason
                          onClicked: { driverEdit.text = det.c.driverName || ""; page.editingDriver = true; Qt.callLater(driverEdit.focusField) } }
                    Btn { text: det.c && det.c.driverPicture ? "Change picture" : "Choose a picture"; icon: "upload"; small: true; available: !page.locked
                          tip: page.lockReason || "A PNG or JPEG. It is cropped to a square."; onClicked: backend.chooseDriverPicture(det.c.id) }
                    Btn { visible: !!det.c && !!det.c.driverPicture; text: "Remove picture"; icon: "trash"; small: true; kind: "ghost"; available: !page.locked
                          tip: page.lockReason; onClicked: backend.removeDriverPicture(det.c.id) }
                }
            }
        }

        Card {                                           // backups
            visible: page.tab === "backups"
            width: det.width
            height: bkCol.implicitHeight + 40
            Column {
                id: bkCol
                width: parent.width; spacing: 14
                Item {
                    width: parent.width; height: 34
                    CardHead { icon: "archive"; title: "Backups"; width: parent.width - backupBtn.width - 10; anchors.verticalCenter: parent.verticalCenter }
                    Btn { id: backupBtn; objectName: "backupNowBtn"; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                          text: "Back up now"; icon: "plus"; small: true; available: !page.locked; tip: page.lockReason
                          onClicked: { dlg.mode = "backup"; dlg.title = "Back up " + det.c.name; dlg.message = "Keeps a copy of this career as it is now. You can restore it any time."
                                       dlg.withName = false; dlg.withNotes = true; dlg.notes = ""; dlg.confirmText = "Back up"; dlg.confirmKind = "primary"; dlg.open() } }
                }
                Text { width: parent.width; wrapMode: Text.WordWrap; color: Theme.muted; font.family: Theme.body; font.pixelSize: 13
                       text: "A backup is made automatically after every play session (the last 5 are kept). Restoring takes a backup of the current state first, so it can be undone." }
                Repeater {
                    model: page.backups
                    delegate: Rectangle {
                        required property var modelData
                        width: bkCol.width; height: 58; radius: Theme.radiusSm
                        color: bh.hovered ? Theme.cardHi : Theme.bg2; border.color: Theme.line
                        HoverHandler { id: bh }
                        Icon { x: 14; anchors.verticalCenter: parent.verticalCenter; name: page.kindIcon(modelData.kind); size: 18; color: Theme.muted }
                        Column {
                            x: 46; anchors.verticalCenter: parent.verticalCenter; spacing: 3
                            width: parent.width - 46 - bkActions.width - 20
                            Text { text: page.kindLabel(modelData.kind) + (modelData.note && modelData.kind === "manual" ? "  ·  " + modelData.note : "")
                                   color: Theme.text; font.family: Theme.body; font.pixelSize: 14; font.weight: Font.DemiBold; width: parent.width; elide: Text.ElideRight }
                            Text { text: Theme.ago(modelData.created) + "  ·  " + modelData.created.slice(0, 16) + "  ·  " + Theme.fmtSize(modelData.size)
                                   color: Theme.muted; font.family: Theme.body; font.pixelSize: 12; width: parent.width; elide: Text.ElideRight }
                        }
                        Row {
                            id: bkActions
                            anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter; spacing: 4
                            Btn { text: "Restore"; small: true; available: !page.locked; tip: page.lockReason
                                  onClicked: { page.pendingBackup = modelData; dlg.mode = "restore"; dlg.title = "Restore this backup?"
                                               dlg.message = "'" + det.c.name + "' goes back to how it was " + Theme.ago(modelData.created) + " (" + modelData.created.slice(0, 16) + "). Its current progress is backed up first, so you can undo this."
                                               dlg.withName = false; dlg.withNotes = false; dlg.confirmText = "Restore"; dlg.confirmKind = "primary"; dlg.open() } }
                            IconBtn { icon: "trash"; tip: "Delete backup"; danger: true; available: !page.locked
                                      onClicked: { page.pendingBackup = modelData; dlg.mode = "deleteBackup"; dlg.title = "Delete this backup?"
                                                   dlg.message = page.kindLabel(modelData.kind) + " from " + modelData.created.slice(0, 16) + " is removed for good."
                                                   dlg.withName = false; dlg.withNotes = false; dlg.confirmText = "Delete"; dlg.confirmKind = "danger"; dlg.open() } }
                        }
                    }
                }
                Text { visible: page.backups.length === 0; text: "No backups yet."; color: Theme.dim; font.family: Theme.body; font.pixelSize: 13 }
            }
        }

        Card {                                           // the files, as a folder browser
            visible: page.tab === "files"
            width: det.width
            height: filesCol.implicitHeight + 40
            Column {
                id: filesCol
                width: parent.width; spacing: Theme.s3
                Item {                                   // where we are: up, the path, open in the file manager
                    width: parent.width; height: 34
                    IconBtn { id: upBtn; icon: "arrow"; rotation: 180; tip: "Up one folder"; available: page.dir !== ""; onClicked: page.upDir()
                              anchors.verticalCenter: parent.verticalCenter }
                    Row {
                        anchors.left: upBtn.right; anchors.leftMargin: 8; anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - upBtn.width - folderBtn.width - 26; clip: true; spacing: 2
                        Repeater {
                            model: [det.c ? det.c.name : ""].concat(page.dir === "" ? [] : page.dir.split("/"))
                            delegate: Row {
                                required property var modelData
                                required property int index
                                spacing: 2
                                Text { visible: index > 0; text: "›"; color: Theme.dim; font.family: Theme.body; font.pixelSize: 14; anchors.verticalCenter: parent.verticalCenter }
                                Rectangle {
                                    width: crumb.implicitWidth + 14; height: 26; radius: Theme.radiusXs
                                    color: ch.hovered ? Theme.hoverLayer : "transparent"
                                    HoverHandler { id: ch; cursorShape: Qt.PointingHandCursor }
                                    TapHandler { onTapped: page.openDir(page.dir.split("/").slice(0, index).join("/")) }
                                    Text { id: crumb; anchors.centerIn: parent; text: modelData
                                           color: index === (page.dir === "" ? 0 : page.dir.split("/").length) ? Theme.text : Theme.muted
                                           font.family: index === 0 ? Theme.body : Theme.mono; font.pixelSize: 13; font.weight: Font.Medium }
                                }
                            }
                        }
                    }
                    Btn { id: folderBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                          text: "Open folder"; icon: "folder"; small: true; kind: "ghost"; tip: "Show this career in the system's file manager"
                          onClicked: backend.openCareerFolder(det.c.id) }
                }
                Rectangle {                              // the column titles
                    width: parent.width; height: 28; radius: Theme.radiusXs; color: Theme.alpha(Theme.bg2, 0.6)
                    Text { x: 44; anchors.verticalCenter: parent.verticalCenter; text: "NAME"; color: Theme.muted; font.family: Theme.body; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1 }
                    Text { x: parent.width * 0.42; anchors.verticalCenter: parent.verticalCenter; text: "WHAT IT IS"; color: Theme.muted; font.family: Theme.body; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1 }
                    Text { anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter; text: "SIZE"; color: Theme.muted; font.family: Theme.body; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1 }
                }
                ListView {                               // only the rows on screen exist
                    id: fileList
                    objectName: "careerFileList"
                    width: parent.width
                    height: Math.max(120, Math.min(page.listing.length * 40, 400))
                    clip: true; boundsBehavior: Flickable.StopAtBounds
                    model: page.listing
                    C.ScrollBar.vertical: ScrollBarV {}
                    delegate: Rectangle {
                        required property var modelData
                        width: fileList.width - 10; height: 40; radius: Theme.radiusSm
                        color: fh.hovered ? Theme.hoverLayer : "transparent"
                        HoverHandler { id: fh; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: modelData.folder ? page.openDir((page.dir === "" ? "" : page.dir + "/") + modelData.name) : page.openFile(modelData.file) }
                        Icon { x: 12; anchors.verticalCenter: parent.verticalCenter; size: 17
                               color: modelData.folder ? Theme.accentText : Theme.muted
                               name: modelData.folder ? "folder" : modelData.name.endsWith(".json") ? "sliders" : modelData.name.endsWith(".db") ? "box" : "logs" }
                        Text { x: 44; anchors.verticalCenter: parent.verticalCenter; width: parent.width * 0.42 - 54; elide: Text.ElideMiddle
                               text: modelData.name; color: Theme.text; font.family: Theme.mono; font.pixelSize: 12 }
                        Text { x: parent.width * 0.42; anchors.verticalCenter: parent.verticalCenter; width: parent.width * 0.58 - 90; elide: Text.ElideRight
                               text: modelData.folder ? modelData.count + (modelData.count === 1 ? " file" : " files") : modelData.file.desc
                               color: Theme.dim; font.family: Theme.body; font.pixelSize: 12 }
                        Text { anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter
                               text: Theme.fmtSize(modelData.size); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 12 }
                    }
                }
                Text { visible: page.files.length === 0; text: "This career has no files yet: it gets them the first time you play it."; color: Theme.dim
                       font.family: Theme.body; font.pixelSize: 13; width: parent.width; wrapMode: Text.WordWrap }
                Text { visible: page.files.length > 0; width: parent.width; wrapMode: Text.WordWrap; color: Theme.dim; font.family: Theme.body; font.pixelSize: 12
                       text: "Click a folder to open it, a file to look inside (read-only). The game encrypts its progress files, so those show as raw bytes." }
            }
        }
    }

    // ---------------------------------------------------------------- layouts
    Item {                                              // wide: list | details
        visible: page.twoPane && page.list.length > 0
        anchors.top: header.bottom; anchors.topMargin: 16; anchors.bottom: parent.bottom
        x: page.pad; width: page.width - 2 * page.pad
        ListView {
            WheelScroll {}
            id: listView
            width: 320; height: parent.height
            clip: true; spacing: 4
            boundsBehavior: Flickable.StopAtBounds
            model: page.list
            C.ScrollBar.vertical: ScrollBarV {}
            delegate: CareerRow { required property var modelData; career: modelData; width: listView.width - 12 }
        }
        Flickable {
            WheelScroll {}
            id: wideScroll
            x: listView.width + 24; width: parent.width - x; height: parent.height
            contentHeight: wideDetail.implicitHeight + 32
            clip: true; boundsBehavior: Flickable.StopAtBounds
            C.ScrollBar.vertical: ScrollBarV {}
            Detail { id: wideDetail; width: parent.width - 14 }
        }
    }
    Flickable {                                         // narrow: list above details
        WheelScroll {}
        id: narrowScroll
        visible: !page.twoPane && page.list.length > 0
        C.ScrollBar.vertical: ScrollBarV {}
        anchors.top: header.bottom; anchors.topMargin: 16; anchors.bottom: parent.bottom
        x: page.pad; width: page.width - 2 * page.pad
        contentHeight: narrowCol.implicitHeight + 32
        clip: true; boundsBehavior: Flickable.StopAtBounds
        Column {
            id: narrowCol
            width: parent.width - 14; spacing: 18
            Column {
                width: parent.width; spacing: 4
                Repeater { model: page.list; delegate: CareerRow { required property var modelData; career: modelData; width: narrowCol.width } }
            }
            Detail { width: parent.width }
        }
    }

    Column {                                            // empty state
        visible: page.list.length === 0
        anchors.centerIn: parent
        spacing: 14
        Icon { name: "flag"; size: 54; stroke: 1.2; color: Theme.dim; anchors.horizontalCenter: parent.horizontalCenter }
        Text { text: "No careers yet"; color: Theme.text; font.family: Theme.display; font.pixelSize: 22; font.weight: Font.Bold; anchors.horizontalCenter: parent.horizontalCenter }
        Text { text: "Press Play on Home and a career is created for you,\nor import one you exported before."
               horizontalAlignment: Text.AlignHCenter; color: Theme.muted; font.family: Theme.body; font.pixelSize: 14; anchors.horizontalCenter: parent.horizontalCenter }
    }

    FileViewerDialog { id: viewer }
    ModalDialog {                                       // connect the career to a server: check it, then sign in
        id: connectDlg
        objectName: "connectDialog"
        property var check: null                        // what the server said of itself
        property bool checking: false
        readonly property bool ready: !!check && check.ok && check.supported && check.address === server
        title: "Connect " + (page.sel ? "'" + page.sel.name + "'" : "") + " to a server"
        message: "Type the server's address, from whoever runs it. The career keeps its saves."
        withServer: true
        confirmText: "Sign in"; altText: "Create account"
        confirmAvailable: ready; altAvailable: ready
        onServerChanged: if (check && check.address !== server) check = null
        onServerAccepted: { if (server.trim() !== "") { checking = true; backend.checkServer(server) } }
        onConfirmed: backend.connectCareer(page.sel.id, server, keepConnected.checked, false)
        onAlt: backend.connectCareer(page.sel.id, server, keepConnected.checked, true)
        Btn { objectName: "checkServerBtn"; text: connectDlg.checking ? "Checking…" : "Check the server"; icon: "refresh"; small: true
              available: !connectDlg.checking && connectDlg.server.trim() !== ""
              onClicked: { connectDlg.checking = true; backend.checkServer(connectDlg.server) } }
        Row {
            visible: !!connectDlg.check
            width: parent.width; spacing: 10
            Icon { id: checkIcon; size: 18; anchors.verticalCenter: parent.verticalCenter
                   name: connectDlg.ready ? "check" : "alert"; color: connectDlg.ready ? Theme.green : Theme.red }
            Text {
                width: parent.width - checkIcon.width - 10; wrapMode: Text.WordWrap
                font.family: Theme.body; font.pixelSize: 14; color: connectDlg.ready ? Theme.text : Theme.red
                text: { const c = connectDlg.check
                        if (!c) return ""
                        if (!c.ok) return c.why
                        if (!c.supported) return c.name + " does not run Real Racing 3 " + c.version + ". It runs " + (c.versions || "no version") + "."
                        return c.name + " runs Real Racing 3 " + c.version + ". Sign in, or create your account on its page." }
            }
        }
        Row {
            spacing: 8; height: 30
            Toggle { id: keepConnected; checked: true; anchors.verticalCenter: parent.verticalCenter }
            Text { text: "Keep me signed in"; color: Theme.muted; font.family: Theme.body; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter }
        }
    }
    Connections {
        target: backend
        function onServerChecked(result) { connectDlg.checking = false; connectDlg.check = result }
    }
    ModalDialog {
        id: dlg
        property string mode
        onConfirmed: {
            if (mode === "new") backend.newCareer(name, notes)
            else if (mode === "disconnect" && page.sel) backend.disconnectCareer(page.sel.id)
            else if (mode === "backup" && page.sel) backend.backupCareer(page.sel.id, notes)
            else if (mode === "restore" && page.sel && page.pendingBackup) backend.restoreBackup(page.sel.id, page.pendingBackup.id)
            else if (mode === "deleteBackup" && page.sel && page.pendingBackup) backend.deleteBackup(page.sel.id, page.pendingBackup.id)
            else if (mode === "delete" && page.sel) backend.deleteCareer(page.sel.id)
        }
    }
}
