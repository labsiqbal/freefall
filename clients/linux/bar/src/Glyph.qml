import QtQuick
import QtQuick.Shapes

Item {
    id: glyph
    property string name
    property color ink
    implicitWidth: 18
    implicitHeight: 18
    readonly property var lines: ({
        "up": "M12 20V4 M5 11L12 4L19 11",
        "down": "M6 9L12 15L18 9",
        "close": "M6 6L18 18 M18 6L6 18",
        "copy": "M9 9H20V20H9Z M15 5V4H4V15H5",
        "check": "M4 12L10 18L20 6",
        "eye": "M2 12Q12 -3 22 12Q12 27 2 12Z M15 12A3 3 0 1 1 9 12A3 3 0 1 1 15 12Z",
        "cursor": "M5 3L20 12L13 13L10 21Z",
        "play": "M6 4V20L20 12Z",
        "display": "M3 4H21V17H3Z M8 21H16 M12 17V21",
        "stop": "M6 6H18V18H6Z",
        "shrink": "M5 12H19",
        "grip": "M8 5V5.2M16 5V5.2M8 12V12.2M16 12V12.2M8 19V19.2M16 19V19.2"
    })
    Shape {
        width: 24
        height: 24
        scale: glyph.width / 24
        transformOrigin: Item.TopLeft
        ShapePath {
            fillColor: glyph.name === "stop" ? glyph.ink : "transparent"
            strokeColor: glyph.ink
            strokeWidth: glyph.name === "grip" ? 3.4 : 2
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: glyph.lines[glyph.name] || "" }
        }
    }
}
