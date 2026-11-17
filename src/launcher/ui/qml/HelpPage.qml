import QtQuick
import QtQuick.Controls.Basic as C

// Help: the documentation, laid out like a documentation site.
// Left: search and the topics in groups. Middle: the topic (breadcrumb, title, lead, sections, tables,
// commands with a Copy button, callouts, steps, previous/next). Right: "On this page", following the scroll.
// Search lists matching sections with excerpts; opening one highlights every match and jumps to it.
Item {
    id: page
    objectName: "helpPage"
    function testSearch(q) { query = q; searchField.text = q; if (results.length) open(results[0].id, q, results[0].index) }
    readonly property var topics: backend.docTopics()
    property string topicId: topics.length ? topics[0].id : ""
    property string query: ""
    property string inTerm: ""                       // term highlighted in the open topic
    readonly property var results: query.trim().length >= 2 ? backend.docSearch(query) : []
    readonly property var doc: backend.docTopic(topicId, colors(), inTerm)
    readonly property var hitBlocks: { const out = []; (doc.blocks || []).forEach((b, i) => { if (b.hit) out.push(i) }); return out }
    property int hitPos: 0
    readonly property bool compact: width < 900
    readonly property bool wideOutline: width >= 1240 && (doc.outline || []).length > 1
    readonly property real pad: width < 760 ? 20 : 40

    function colors() {
        return { text: String(Theme.text), muted: String(Theme.muted), link: String(Theme.accentText), codeBg: String(Theme.cardHi),
                 codeText: String(Theme.text), match: String(Theme.alpha(Theme.amber, Theme.dark ? 0.45 : 0.35)), mono: Theme.mono }
    }
    function open(id, term, block) {
        topicId = id
        inTerm = term || ""
        hitPos = 0
        Qt.callLater(() => { if (block !== undefined && block > 0) scrollToBlock(block); else scroller.contentY = 0 })
    }
    // A link opens its topic one event later: the text that was clicked is replaced by the new topic and must
    // not be destroyed while it is still handling the click.
    function follow(link) {
        if (link.startsWith("topic:")) Qt.callLater(page.open, link.slice(6), "", 0)
        else if (/^https?:\/\//.test(link)) Qt.openUrlExternally(link)
    }
    function scrollToBlock(i) {
        const it = blocks.itemAt(i)
        if (it) scroller.contentY = Math.max(0, Math.min(it.y - 16, scroller.contentHeight - scroller.height))
    }
    function stepHit(d) {
        if (!hitBlocks.length) return
        hitPos = (hitPos + d + hitBlocks.length) % hitBlocks.length
        scrollToBlock(hitBlocks[hitPos])
    }
    function clearSearch() { query = ""; searchField.text = ""; inTerm = "" }
    Shortcut { sequence: "Ctrl+K"; enabled: page.visible; onActivated: searchField.focusField() }
    Shortcut { sequence: "Ctrl+F"; enabled: page.visible; onActivated: searchField.focusField() }

    // ================================================================== left: search + topics / results
    Rectangle {
        id: side
        visible: !page.compact
        width: page.compact ? 0 : 290; height: parent.height
        color: Theme.bg
        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.line }
        Column {
            id: sideHead
            x: Theme.s5; y: 28; width: parent.width - 2 * Theme.s5; spacing: Theme.s4
            Text { text: "Help"; color: Theme.text; font.family: Theme.display; font.pixelSize: 28; font.weight: Font.Bold }
            Item {
                width: parent.width; height: 38
                Field {
                    id: searchField
                    anchors.fill: parent; icon: "search"; placeholder: "Search the help"
                    onEdited: (t) => page.query = t
                    onAccepted: if (page.results.length) page.open(page.results[0].id, page.query.trim(), page.results[0].index)
                    Keys.onEscapePressed: page.clearSearch()
                }
                Text { visible: searchField.text === ""; anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
                       text: "Ctrl K"; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 11 }
                IconBtn { visible: searchField.text !== ""; size: 28; anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter
                          icon: "close"; tip: "Clear the search (Esc)"; onClicked: page.clearSearch() }
            }
        }
        Flickable {
            anchors.top: sideHead.bottom; anchors.topMargin: Theme.s4; anchors.bottom: parent.bottom
            width: parent.width
            contentHeight: navCol.implicitHeight + 24
            clip: true; boundsBehavior: Flickable.StopAtBounds
            C.ScrollBar.vertical: ScrollBarV {}
            WheelScroll {}
            Column {
                id: navCol
                width: parent.width
                // topics, in groups
                Repeater {
                    model: page.query.trim().length >= 2 ? [] : ["Get started", "Use the launcher", "Monitor", "Files and troubleshooting"]
                    delegate: Column {
                        required property string modelData
                        width: navCol.width
                        Text { x: Theme.s5; topPadding: Theme.s4; bottomPadding: Theme.s2; text: modelData.toUpperCase()
                               color: Theme.muted; font.family: Theme.body; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1 }
                        Repeater {
                            model: page.topics.filter(t => t.group === modelData)
                            delegate: Rectangle {
                                required property var modelData
                                readonly property bool on: modelData.id === page.topicId
                                x: Theme.s3; width: navCol.width - 2 * Theme.s3; height: 36; radius: Theme.radiusSm
                                color: on ? Theme.cardHi : nh.hovered ? Theme.hoverLayer : "transparent"
                                Rectangle { visible: on; width: 3; height: 16; radius: 2; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                                Text { x: Theme.s4; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 2 * Theme.s4; elide: Text.ElideRight
                                       text: modelData.title; color: on || nh.hovered ? Theme.text : Theme.muted
                                       font.family: Theme.body; font.pixelSize: 14; font.weight: on ? Font.DemiBold : Font.Normal }
                                HoverHandler { id: nh; cursorShape: Qt.PointingHandCursor }
                                TapHandler { onTapped: page.open(modelData.id, "", 0) }
                            }
                        }
                    }
                }
                // search results
                Text {
                    visible: page.query.trim().length >= 2
                    x: Theme.s5; bottomPadding: Theme.s2
                    text: page.results.length ? page.results.length + (page.results.length === 1 ? " result" : " results") : "No results for “" + page.query.trim() + "”"
                    color: Theme.muted; font.family: Theme.body; font.pixelSize: 12
                }
                Repeater {
                    model: page.results
                    delegate: Rectangle {
                        required property var modelData
                        x: Theme.s3; width: navCol.width - 2 * Theme.s3; height: resCol.implicitHeight + 20; radius: Theme.radiusSm
                        color: rh.hovered ? Theme.hoverLayer : "transparent"
                        Column {
                            id: resCol
                            x: Theme.s4; y: 10; width: parent.width - 2 * Theme.s4; spacing: 3
                            Text { text: modelData.title + (modelData.section ? "  ›  " + modelData.section : ""); color: Theme.text; font.family: Theme.body
                                   font.pixelSize: 13; font.weight: Font.DemiBold; width: parent.width; elide: Text.ElideRight }
                            Text {
                                visible: modelData.snippet !== ""
                                width: parent.width; wrapMode: Text.WordWrap; maximumLineCount: 3; elide: Text.ElideRight
                                textFormat: Text.StyledText
                                text: { const q = page.query.trim(), s = modelData.snippet.replace(/&/g, "&amp;").replace(/</g, "&lt;")
                                        const i = s.toLowerCase().indexOf(q.toLowerCase())
                                        return i < 0 ? s : s.slice(0, i) + "<b><font color='" + Theme.accentText + "'>" + s.slice(i, i + q.length) + "</font></b>" + s.slice(i + q.length) }
                                color: Theme.muted; font.family: Theme.body; font.pixelSize: 12
                            }
                        }
                        HoverHandler { id: rh; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: page.open(modelData.id, page.query.trim(), modelData.index) }
                    }
                }
            }
        }
    }

    // ================================================================== middle: the topic
    Item {
        id: main
        anchors.left: page.compact ? parent.left : side.right; anchors.right: outlinePane.left
        anchors.top: parent.top; anchors.bottom: parent.bottom

        Item {                                          // pinned header
            id: head
            x: page.pad; y: 24; width: parent.width - 2 * page.pad
            height: compactBar.visible ? 132 : 78
            Row {                                       // narrow: topic list and search above the title
                id: compactBar
                visible: page.compact
                width: parent.width; spacing: Theme.s2
                SelectBox { width: Math.min(300, parent.width * 0.5); model: page.topics.map(t => ({ value: t.id, label: t.title }))
                            value: page.topicId; onPicked: (v) => page.open(v, "", 0) }
                Field { width: parent.width - 308; icon: "search"; placeholder: "Search"
                        onAccepted: { const r = backend.docSearch(text); if (r.length) page.open(r[0].id, text.trim(), r[0].index) } }
            }
            Column {
                y: compactBar.visible ? 54 : 0
                width: parent.width; spacing: 6
                Text { text: "Help  ›  " + (page.doc.group || ""); color: Theme.muted; font.family: Theme.body; font.pixelSize: 13 }
                Text { text: page.doc.title || ""; color: Theme.text; font.family: Theme.display; font.pixelSize: page.width < 760 ? 24 : 30; font.weight: Font.Bold
                       width: parent.width; elide: Text.ElideRight }
            }
            Rectangle {                                 // in-topic matches: count and up/down
                visible: page.inTerm !== ""
                anchors.right: parent.right; y: compactBar.visible ? 92 : 40
                width: hitRow.implicitWidth + 16; height: 34; radius: Theme.radiusSm; color: Theme.cardHi; border.color: Theme.line
                Row {
                    id: hitRow
                    anchors.centerIn: parent; spacing: 2
                    Text { text: page.hitBlocks.length ? (page.hitPos + 1) + " of " + page.hitBlocks.length + "  “" + page.inTerm + "”" : "No match in this topic"
                           color: Theme.text; font.family: Theme.body; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter; rightPadding: 6 }
                    IconBtn { size: 28; icon: "arrow"; rotation: -90; tip: "Previous match"; available: page.hitBlocks.length > 1; onClicked: page.stepHit(-1) }
                    IconBtn { size: 28; icon: "arrow"; rotation: 90; tip: "Next match (Enter)"; available: page.hitBlocks.length > 1; onClicked: page.stepHit(1) }
                    IconBtn { size: 28; icon: "close"; tip: "Stop highlighting"; onClicked: page.inTerm = "" }
                }
            }
            Rectangle { x: -page.pad; y: parent.height + 14; width: parent.width + 2 * page.pad; height: 1; color: Theme.line
                        opacity: scroller.contentY > 2 ? 1 : 0; Behavior on opacity { NumberAnimation { duration: Theme.normal } } }
        }
        Shortcut { sequence: "Return"; enabled: page.visible && page.inTerm !== "" && !searchField.activeFocus; onActivated: page.stepHit(1) }

        Flickable {
            id: scroller
            anchors.top: head.bottom; anchors.topMargin: 16; anchors.bottom: parent.bottom
            width: parent.width
            contentHeight: article.implicitHeight + 40
            clip: true; boundsBehavior: Flickable.StopAtBounds
            C.ScrollBar.vertical: ScrollBarV {}
            WheelScroll {}
            Column {
                id: article
                x: page.pad; width: Math.min(scroller.width - 2 * page.pad, 860)
                spacing: Theme.s4
                Repeater {
                    id: blocks
                    model: page.doc.blocks || []
                    delegate: Loader {
                        id: ld
                        required property var modelData
                        required property int index
                        width: article.width
                        readonly property var b: modelData
                        readonly property bool lead: index === 0 && modelData.type === "p"
                        sourceComponent: b.type === "code" ? codeBlock : b.type === "callout" ? calloutBlock : b.type === "table" ? tableBlock
                                       : (b.type === "ul" || b.type === "ol") ? listBlock : (b.type === "h2" || b.type === "h3") ? headingBlock : paraBlock
                    }
                }
                Item { width: 1; height: Theme.s4 }
                Rectangle { width: article.width; height: 1; color: Theme.line }
                Row {                                   // previous / next
                    width: article.width; spacing: Theme.s4
                    component NavCard: Rectangle {
                        property var target
                        property bool forward
                        width: (article.width - Theme.s4) / 2; height: 72; radius: Theme.radius
                        visible: !!target
                        color: ch.hovered ? Theme.cardHover : Theme.card; border.color: ch.hovered ? Theme.lineHi : Theme.line
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            x: Theme.s5; width: parent.width - 2 * Theme.s5; spacing: 4
                            Text { text: forward ? "Next" : "Previous"; color: Theme.muted; font.family: Theme.body; font.pixelSize: 12
                                   horizontalAlignment: forward ? Text.AlignRight : Text.AlignLeft; width: parent.width }
                            Text { text: (forward ? "" : "‹  ") + (target ? target.title : "") + (forward ? "  ›" : ""); color: Theme.accentText
                                   font.family: Theme.body; font.pixelSize: 15; font.weight: Font.DemiBold
                                   horizontalAlignment: forward ? Text.AlignRight : Text.AlignLeft; width: parent.width; elide: Text.ElideRight }
                        }
                        HoverHandler { id: ch; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: page.open(target.id, "", 0) }
                    }
                    NavCard { target: page.doc.prev || null; forward: false }
                    Item { visible: !page.doc.prev; width: (article.width - Theme.s4) / 2; height: 1 }
                    NavCard { target: page.doc.next || null; forward: true }
                }
            }
        }
    }

    // ================================================================== right: on this page
    Item {
        id: outlinePane
        anchors.right: parent.right
        width: page.wideOutline ? 230 : 0; height: parent.height
        visible: page.wideOutline
        readonly property int active: {
            const o = page.doc.outline || []
            let a = 0
            for (let k = 0; k < o.length; k++) { const it = blocks.itemAt(o[k].index); if (it && it.y <= scroller.contentY + 60) a = k }
            if (scroller.contentY >= scroller.contentHeight - scroller.height - 4) a = o.length - 1
            return a
        }
        Column {
            x: 0; y: 132; width: parent.width - Theme.s6; spacing: 2
            Text { text: "ON THIS PAGE"; color: Theme.muted; font.family: Theme.body; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1; bottomPadding: Theme.s2 }
            Repeater {
                model: page.doc.outline || []
                delegate: Item {
                    required property var modelData
                    required property int index
                    width: parent.width; height: Math.max(30, ot.implicitHeight + 10)
                    Rectangle { width: 2; height: parent.height; color: index === outlinePane.active ? Theme.accent : Theme.line }
                    Text { id: ot; x: 14; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 14; wrapMode: Text.WordWrap
                           text: modelData.text; font.family: Theme.body; font.pixelSize: 13
                           color: index === outlinePane.active ? Theme.text : oh.hovered ? Theme.text : Theme.muted
                           font.weight: index === outlinePane.active ? Font.DemiBold : Font.Normal }
                    HoverHandler { id: oh; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: page.scrollToBlock(modelData.index) }
                }
            }
        }
    }

    // ================================================================== block types
    Component {
        id: headingBlock
        Item {
            id: hb
            readonly property var b: parent ? parent.b : ({})
            width: parent ? parent.width : 0
            height: t.implicitHeight + (b.type === "h2" ? 22 : 10)
            TextEdit {
                id: t
                y: parent.height - implicitHeight
                width: parent.width; readOnly: true; selectByMouse: true
                textFormat: TextEdit.RichText; wrapMode: TextEdit.Wrap
                text: hb.b.html || ""; color: Theme.text
                font.family: hb.b.type === "h2" ? Theme.display : Theme.body
                font.pixelSize: hb.b.type === "h2" ? 21 : 17; font.weight: Font.Bold
                selectionColor: Theme.alpha(Theme.accent, 0.45)
            }
        }
    }
    Component {
        id: paraBlock
        TextEdit {
            readonly property var b: parent ? parent.b : ({})
            width: parent.width; readOnly: true; selectByMouse: true
            textFormat: TextEdit.RichText; wrapMode: TextEdit.Wrap
            text: "<div style='line-height:155%;'>" + b.html + "</div>"
            readonly property bool lead: !!parent && parent.lead
            color: lead ? Theme.muted : Theme.text
            font.family: Theme.body; font.pixelSize: lead ? 17 : 15
            selectionColor: Theme.alpha(Theme.accent, 0.45)
            onLinkActivated: (l) => page.follow(l)
            HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.IBeamCursor }
        }
    }
    Component {
        id: listBlock
        Column {
            id: lc
            readonly property var b: parent ? parent.b : ({})
            width: parent ? parent.width : 0; spacing: Theme.s3
            Repeater {
                model: lc.b.html_items || []
                delegate: Item {
                    required property string modelData
                    required property int index
                    width: parent.width; height: Math.max(26, it.implicitHeight)
                    Rectangle {                         // step number, or a bullet
                        visible: lc.b.type === "ol"
                        width: 24; height: 24; radius: 12; color: Theme.accentSoft
                        Text { anchors.centerIn: parent; text: index + 1; color: Theme.accentText; font.family: Theme.body; font.pixelSize: 12; font.weight: Font.Bold }
                    }
                    Rectangle { visible: lc.b.type === "ul"; x: 9; y: 10; width: 6; height: 6; radius: 3; color: Theme.dim }
                    TextEdit {
                        id: it
                        x: 38; y: 2; width: parent.width - 38; readOnly: true; selectByMouse: true
                        textFormat: TextEdit.RichText; wrapMode: TextEdit.Wrap; text: "<div style='line-height:150%;'>" + modelData + "</div>"
                        color: Theme.text; font.family: Theme.body; font.pixelSize: 15
                        selectionColor: Theme.alpha(Theme.accent, 0.45)
                        onLinkActivated: (l) => page.follow(l)
                        HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.IBeamCursor }
                    }
                }
            }
        }
    }
    Component {
        id: codeBlock
        Rectangle {
            id: cb
            readonly property var b: parent ? parent.b : ({})
            property bool copied: false
            width: parent ? parent.width : 0; height: codeText.implicitHeight + 44 + 24
            radius: Theme.radius; color: Theme.logBg; border.color: b.hit ? Theme.amber : Theme.line
            Rectangle {                                 // header: label + Copy
                width: parent.width; height: 40; radius: Theme.radius; color: Theme.bg2
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: Theme.radius; color: Theme.bg2 }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
                Row { x: Theme.s4; anchors.verticalCenter: parent.verticalCenter; spacing: Theme.s2
                    Icon { name: "logs"; size: 14; color: Theme.muted; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: "Terminal"; color: Theme.muted; font.family: Theme.body; font.pixelSize: 12; font.weight: Font.DemiBold; anchors.verticalCenter: parent.verticalCenter } }
                Btn {
                    anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                    small: true; kind: "ghost"; icon: cb.copied ? "check" : "copy"; text: cb.copied ? "Copied" : "Copy"
                    onClicked: { backend.copyText(cb.b.text); cb.copied = true; resetCopied.restart() }
                }
                Timer { id: resetCopied; interval: 1600; onTriggered: cb.copied = false }
            }
            TextEdit {
                id: codeText
                x: Theme.s4; y: 40 + 12; width: parent.width - 2 * Theme.s4
                readOnly: true; selectByMouse: true; textFormat: TextEdit.PlainText; wrapMode: TextEdit.WrapAnywhere
                text: cb.b.text; color: Theme.text; font.family: Theme.mono; font.pixelSize: 13
                selectionColor: Theme.alpha(Theme.accent, 0.45)
            }
        }
    }
    Component {
        id: calloutBlock
        Rectangle {
            id: co
            readonly property var b: parent ? parent.b : ({})
            readonly property color tint: b.kind === "Tip" ? Theme.green : b.kind === "Important" || b.kind === "Warning" ? Theme.amber : Theme.accentText
            width: parent ? parent.width : 0; height: ct.implicitHeight + 28 + 22
            radius: Theme.radius; color: Theme.alpha(tint, Theme.dark ? 0.08 : 0.07); border.color: Theme.alpha(tint, 0.3)
            Rectangle { width: 3; height: parent.height - 16; radius: 2; x: 0; anchors.verticalCenter: parent.verticalCenter; color: parent.tint }
            Row { x: Theme.s5; y: 14; spacing: Theme.s2
                Icon { name: co.b.kind === "Tip" ? "sparkle" : co.b.kind === "Note" ? "info" : "alert"; size: 16; color: co.tint; anchors.verticalCenter: parent.verticalCenter }
                Text { text: co.b.kind || ""; color: co.tint; font.family: Theme.body; font.pixelSize: 13; font.weight: Font.Bold; anchors.verticalCenter: parent.verticalCenter } }
            TextEdit {
                id: ct
                x: Theme.s5; y: 14 + 24; width: parent.width - 2 * Theme.s5
                readOnly: true; selectByMouse: true; textFormat: TextEdit.RichText; wrapMode: TextEdit.Wrap
                text: "<div style='line-height:150%;'>" + (co.b.html || "") + "</div>"; color: Theme.text; font.family: Theme.body; font.pixelSize: 14
                selectionColor: Theme.alpha(Theme.accent, 0.45)
                onLinkActivated: (l) => page.follow(l)
                HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.IBeamCursor }
            }
        }
    }
    Component {
        id: tableBlock
        Rectangle {
            id: tb
            readonly property var b: parent ? parent.b : ({})
            readonly property var rows: b.html_rows || []
            readonly property int cols: rows.length ? rows[0].length : 1
            readonly property var ratios: cols === 2 ? [0.34, 0.66] : cols === 3 ? [0.26, 0.37, 0.37] : Array(cols).fill(1 / cols)
            width: parent ? parent.width : 0; height: tcol.implicitHeight + 2
            radius: Theme.radius; color: Theme.card; border.color: b.hit ? Theme.amber : Theme.line
            clip: true
            Column {
                id: tcol
                x: 1; y: 1; width: parent.width - 2
                Repeater {
                    model: tb.rows
                    delegate: Rectangle {
                        id: trow
                        required property var modelData
                        required property int index
                        readonly property bool header: index === 0
                        width: tcol.width; height: cellRow.implicitHeight
                        color: header ? Theme.cardHi : "transparent"
                        Rectangle { visible: index > 0; width: parent.width; height: 1; color: Theme.line }
                        Row {
                            id: cellRow
                            Repeater {
                                model: modelData
                                delegate: Item {
                                    required property string modelData
                                    required property int index
                                    width: tcol.width * tb.ratios[index]; height: cellText.implicitHeight + 20
                                    TextEdit {
                                        id: cellText
                                        x: Theme.s4; y: 10; width: parent.width - 2 * Theme.s4
                                        readOnly: true; selectByMouse: true; textFormat: TextEdit.RichText; wrapMode: TextEdit.Wrap
                                        text: modelData; color: Theme.text
                                        font.family: Theme.body; font.pixelSize: trow.header ? 13 : 14
                                        font.weight: trow.header ? Font.DemiBold : Font.Normal
                                        selectionColor: Theme.alpha(Theme.accent, 0.45)
                                        onLinkActivated: (l) => page.follow(l)
                                        HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.IBeamCursor }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
