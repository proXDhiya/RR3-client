pragma Singleton
import QtQuick

// Colours, type and corners of RR3 Launcher, after the game's own blues (navy, sky blue, light blue).
// Dark or light (follows the system unless chosen in Settings).
// Corners use three sizes only: 4, 6, 8 px.
QtObject {
    id: theme
    property string mode: "system"                    // "system", "dark" or "light"
    // "system": the desktop's light or dark setting where Qt can read it (Qt 6.5 and later), else dark
    readonly property bool wantDark: mode === "dark"
        || (mode === "system" && !(typeof Qt.ColorScheme !== "undefined" && Qt.styleHints.colorScheme === Qt.ColorScheme.Light))
    // A theme change is instant: colour animations (hover fades) are off while the colours flip.
    property bool switching: false
    property bool dark: true                          // set only here, never bound, so switching is on first
    Component.onCompleted: dark = wantDark
    onWantDarkChanged: { switching = true; dark = wantDark; Qt.callLater(() => theme.switching = false) }

    readonly property color bg: dark ? "#060a12" : "#f3f6fb"
    readonly property color bg2: dark ? "#09101b" : "#e9eef6"
    readonly property color panel: dark ? "#0d1420" : "#ffffff"
    readonly property color card: dark ? "#0f1724" : "#ffffff"
    readonly property color cardHi: dark ? "#142033" : "#edf2f9"
    readonly property color cardHover: dark ? "#152237" : "#f5f8fc"
    readonly property color line: dark ? "#1a2537" : "#dbe3ee"
    readonly property color lineHi: dark ? "#26354c" : "#c5d1e1"
    readonly property color text: dark ? "#eef3fb" : "#0e1726"
    readonly property color muted: dark ? "#8696ad" : "#55637a"
    readonly property color dim: dark ? "#5a6a82" : "#8996a9"
    readonly property color accent: dark ? "#1f6fff" : "#0a5ce8"
    readonly property color accent2: dark ? "#4da3ff" : "#3b82f6"
    readonly property color accentHover: dark ? "#3a83ff" : "#084fc9"
    readonly property color accentText: dark ? "#62a8ff" : "#0a54d6"
    readonly property color accentSoft: dark ? "#0e1d3a" : "#e8f0ff"
    readonly property color cyan: dark ? "#39c6f4" : "#0590c4"
    readonly property color green: dark ? "#2bd67b" : "#139c55"
    readonly property color amber: dark ? "#ffb52e" : "#b97800"
    readonly property color red: dark ? "#ff4757" : "#d92a3a"
    readonly property color violet: dark ? "#a98bff" : "#6d4ef0"
    readonly property color track: dark ? "#223047" : "#d5deea"
    readonly property color trackHover: dark ? "#2c3c56" : "#c3cfdf"
    readonly property color tooltip: dark ? "#1c2a40" : "#14213a"
    readonly property color overlay: dark ? "#b0000000" : "#66000000"
    readonly property color logBg: dark ? "#070c15" : "#f8fafd"
    readonly property color logText: dark ? "#c8d3e4" : "#253247"
    readonly property color grid: dark ? "#162133" : "#e7edf5"
    readonly property color gridBase: dark ? "#22314a" : "#d0d9e5"
    readonly property color cursor: dark ? "#34465f" : "#b3c0d2"

    property string display: "Inter"                  // replaced by the game's own Eurostile Extended when available
    readonly property string body: "Inter"
    readonly property string mono: "JetBrains Mono"
    readonly property var locale: Qt.locale("en_GB")       // the launcher is in English: dates too, whatever the system language

    // spacing on a 4 px grid (Fluent 2 ramp)
    readonly property int s1: 4
    readonly property int s2: 8
    readonly property int s3: 12
    readonly property int s4: 16
    readonly property int s5: 20
    readonly property int s6: 24
    readonly property int s8: 32
    // interaction states (Material 3 state layers): a tint of the content colour over the control
    readonly property color hoverLayer: alpha(text, 0.08)
    readonly property color pressLayer: alpha(text, 0.12)
    readonly property real disabledOpacity: 0.38
    readonly property int tooltipDelay: 450

    readonly property int radius: 8                    // cards, panels, dialogs, hero
    readonly property int radiusSm: 6                  // buttons, inputs, menus, switches
    readonly property int radiusXs: 4                  // chips, bars, small marks
    readonly property int fast: 120
    readonly property int normal: 200

    function alpha(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }
    function fmtSize(n) {
        if (n === undefined || n === null) return "unknown"
        const u = ["B", "KB", "MB", "GB", "TB"]; let i = 0
        while (n >= 1024 && i < u.length - 1) { n /= 1024; i++ }
        return (i === 0 ? n.toFixed(0) : n.toFixed(n >= 100 ? 0 : 1)) + " " + u[i]
    }
    function fmtDur(s) {
        s = Math.round(s || 0)
        if (s >= 3600) return Math.floor(s / 3600) + "h " + String(Math.floor(s % 3600 / 60)).padStart(2, "0") + "m"
        return Math.floor(s / 60) + "m " + String(s % 60).padStart(2, "0") + "s"
    }
    property double now: Date.now()                    // ticks every 20 s (Main.qml), so "5 min ago" stays true
    function ago(stamp) {
        if (!stamp) return "never"
        const t = new Date(stamp.replace(" ", "T")).getTime()
        const d = (now - t) / 1000
        if (isNaN(d)) return stamp
        if (d < 60) return "just now"
        if (d < 3600) return Math.floor(d / 60) + " min ago"
        if (d < 86400) return Math.floor(d / 3600) + " h ago"
        if (d < 86400 * 7) return Math.floor(d / 86400) + " d ago"
        return stamp.slice(0, 10)
    }
    function statusColor(s) {
        return s === "ok" ? green : s === "running" ? cyan : (s === "crashed" || s === "error") ? red : muted
    }
}
