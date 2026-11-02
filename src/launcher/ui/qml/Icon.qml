import QtQuick
import QtQuick.Shapes

// Line icons drawn as vector paths (24x24 grid, round caps).
Item {
    id: root
    property string name
    property color color: Theme.text
    property real size: 18
    property real stroke: 1.8
    width: size; height: size

    readonly property var filled: ({ play: true, stop: true, dot: true })
    readonly property var icons: ({
        home: "M3 11.5L12 4l9 7.5 M5.5 10v9.5h13V10 M10 19.5v-5h4v5",
        server: "M4 4.5h16v6H4z M4 13.5h16v6H4z M7.5 7.5h.01 M7.5 16.5h.01 M11 7.5h5 M11 16.5h5",
        globe: "M3 12a9 9 0 1 0 18 0a9 9 0 1 0 -18 0 M3 12h18 M12 3c3 3 3 15 0 18 M12 3c-3 3 -3 15 0 18",
        gift: "M4 11h16v9H4z M3 7.5h18V11H3z M12 7.5V20 M12 7.5C10.5 4 7 3.5 7 6s3 1.5 5 1.5 M12 7.5c1.5-3.5 5-4 5-1.5s-3 1.5-5 1.5",
        flag: "M5 21V4 M5 4h11l-2 4 2 4H5",
        sliders: "M4 6h10 M18 6h2 M4 12h4 M12 12h8 M4 18h12 M14 6a2 2 0 1 0 4 0a2 2 0 1 0 -4 0 M8 12a2 2 0 1 0 4 0a2 2 0 1 0 -4 0 M16 18a2 2 0 1 0 4 0a2 2 0 1 0 -4 0",
        activity: "M3 12h4l3-8 4 16 3-8h4",
        logs: "M7 3h8l4 4v14H7z M15 3v4h4 M10 12h6 M10 16h6",
        play: "M7 4.5v15l12.5-7.5z",
        stop: "M7 6h10a1 1 0 0 1 1 1v10a1 1 0 0 1 -1 1H7a1 1 0 0 1 -1 -1V7a1 1 0 0 1 1 -1z",
        plus: "M12 5v14 M5 12h14",
        archive: "M4 4h16v5H4z M5 9v10h14V9 M10 13h4",
        upload: "M12 16V4 M7 9l5-5 5 5 M4 16v4h16v-4",
        download: "M12 4v12 M7 11l5 5 5-5 M4 16v4h16v-4",
        copy: "M8 8h12v12H8z M16 8V4H4v12h4",
        edit: "M4 20h4L19 9l-4-4L4 16z M13.5 6.5l4 4",
        trash: "M4 7h16 M10 11v6 M14 11v6 M6 7l1 13h10l1-13 M9 7V4h6v3",
        folder: "M3 6.5A1.5 1.5 0 0 1 4.5 5H9l2 2.5h8.5A1.5 1.5 0 0 1 21 9v9.5a1.5 1.5 0 0 1 -1.5 1.5h-15A1.5 1.5 0 0 1 3 18.5z",
        refresh: "M20 11a8 8 0 0 0 -14.5 -4.5L4 8 M4 4v4h4 M4 13a8 8 0 0 0 14.5 4.5L20 16 M20 20v-4h-4",
        arrow: "M5 12h14 M13 6l6 6-6 6",
        chip: "M6 6h12v12H6z M9.5 9.5h5v5h-5z M9 2v4 M15 2v4 M9 18v4 M15 18v4 M2 9h4 M2 15h4 M18 9h4 M18 15h4",
        gauge: "M4.5 18a9 9 0 1 1 15 0 M12 13l4-5",
        memory: "M3 7h18v10H3z M7 7v10 M11 7v10 M15 7v10",
        clock: "M3 12a9 9 0 1 0 18 0a9 9 0 1 0 -18 0 M12 7v5l3 2",
        alert: "M12 3L2 20h20z M12 10v4 M12 17v0.5",
        check: "M5 12.5l4.5 4.5L19 7.5",
        x: "M6 6l12 12 M18 6L6 18",
        search: "M4.5 11a6.5 6.5 0 1 0 13 0a6.5 6.5 0 1 0 -13 0 M16 16l4.5 4.5",
        follow: "M12 4v14 M6 12l6 6 6-6 M5 21h14",
        broom: "M14 3L9.5 11.5 M6 11h8l2 10H4z M8 15v6 M12 15v6",
        lock: "M5 11h14v9H5z M8 11V8a4 4 0 0 1 8 0v3",
        dot: "M8 12a4 4 0 1 0 8 0a4 4 0 1 0 -8 0",
        minimize: "M5 12h14",
        maximize: "M6 6h12v12H6z",
        restore: "M8 8h10v10H8z M6 15V6h9",
        close: "M6 6l12 12 M18 6L6 18",
        display: "M3 4h18v12H3z M9 20h6 M12 16v4",
        volume: "M4 9.5h3.5L12 6v12l-4.5-3.5H4z M15.5 9a4 4 0 0 1 0 6 M18 6.5a7.5 7.5 0 0 1 0 11",
        sparkle: "M12 3v4 M12 17v4 M3 12h4 M17 12h4 M6 6l2.5 2.5 M15.5 15.5L18 18 M6 18l2.5-2.5 M15.5 8.5L18 6",
        box: "M12 3l8 4.5v9L12 21l-8-4.5v-9z M4 7.5l8 4.5 8-4.5 M12 12v9",
        network: "M3 12a9 9 0 1 0 18 0a9 9 0 1 0 -18 0 M3 12h18 M12 3a14 14 0 0 1 0 18 M12 3a14 14 0 0 0 0 18",
        info: "M3 12a9 9 0 1 0 18 0a9 9 0 1 0 -18 0 M12 11v5 M12 8v0.5",
        gamepad: "M7 9h10a4 4 0 0 1 3.9 4.9l-0.8 3.3a2 2 0 0 1 -3.5 0.8L15 16H9l-1.6 2a2 2 0 0 1 -3.5 -0.8l-0.8 -3.3A4 4 0 0 1 7 9z M8 12v3 M6.5 13.5h3",
        cpu: "M5 5h14v14H5z M9 9h6v6H9z M9 2v3 M15 2v3 M9 19v3 M15 19v3 M2 9h3 M2 15h3 M19 9h3 M19 15h3"
    })

    Shape {
        width: 24; height: 24
        scale: root.size / 24
        transformOrigin: Item.TopLeft
        // smooth edges on every Qt (the curve renderer only exists from Qt 6.6)
        layer.enabled: true
        layer.samples: 4
        layer.smooth: true
        ShapePath {
            strokeColor: root.filled[root.name] ? "transparent" : root.color
            fillColor: root.filled[root.name] ? root.color : "transparent"
            strokeWidth: root.stroke
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.icons[root.name] || "" }
        }
    }
}
