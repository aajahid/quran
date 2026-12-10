import QtQuick
import QtQuick.Shapes

// A media glyph drawn to fit the button it sits in: play, pause, the
// skip pair, and restart, designed on a 24 by 24 grid and scaled to
// whatever size the button gives it. Drawn rather than a font glyph,
// so every theme's foreground color works and nothing renders as tofu.
Item {
    id: iconRoot
    property string name: "play"
    property color iconColor: "white"
    implicitWidth: 24
    implicitHeight: 24

    Shape {
        anchors.fill: parent
        transform: Scale {
            origin.x: 0
            origin.y: 0
            xScale: iconRoot.width / 24
            yScale: iconRoot.height / 24
        }

        ShapePath {
            fillColor: iconRoot.name === "play" ? iconRoot.iconColor : "transparent"
            strokeWidth: 0
            startX: 9
            startY: 6
            PathLine { x: 19; y: 12 }
            PathLine { x: 9; y: 18 }
            PathLine { x: 9; y: 6 }
        }

        ShapePath {
            fillColor: iconRoot.name === "pause" ? iconRoot.iconColor : "transparent"
            strokeWidth: 0
            startX: 7
            startY: 6
            PathLine { x: 10.5; y: 6 }
            PathLine { x: 10.5; y: 18 }
            PathLine { x: 7; y: 18 }
            PathLine { x: 7; y: 6 }
        }
        ShapePath {
            fillColor: iconRoot.name === "pause" ? iconRoot.iconColor : "transparent"
            strokeWidth: 0
            startX: 13.5
            startY: 6
            PathLine { x: 17; y: 6 }
            PathLine { x: 17; y: 18 }
            PathLine { x: 13.5; y: 18 }
            PathLine { x: 13.5; y: 6 }
        }

        ShapePath {
            fillColor: iconRoot.name === "next" ? iconRoot.iconColor : "transparent"
            strokeWidth: 0
            startX: 6
            startY: 6
            PathLine { x: 15; y: 12 }
            PathLine { x: 6; y: 18 }
            PathLine { x: 6; y: 6 }
        }
        ShapePath {
            fillColor: iconRoot.name === "next" ? iconRoot.iconColor : "transparent"
            strokeWidth: 0
            startX: 17
            startY: 6
            PathLine { x: 20; y: 6 }
            PathLine { x: 20; y: 18 }
            PathLine { x: 17; y: 18 }
            PathLine { x: 17; y: 6 }
        }

        ShapePath {
            fillColor: iconRoot.name === "previous" ? iconRoot.iconColor : "transparent"
            strokeWidth: 0
            startX: 18
            startY: 6
            PathLine { x: 9; y: 12 }
            PathLine { x: 18; y: 18 }
            PathLine { x: 18; y: 6 }
        }
        ShapePath {
            fillColor: iconRoot.name === "previous" ? iconRoot.iconColor : "transparent"
            strokeWidth: 0
            startX: 4
            startY: 6
            PathLine { x: 7; y: 6 }
            PathLine { x: 7; y: 18 }
            PathLine { x: 4; y: 18 }
            PathLine { x: 4; y: 6 }
        }

        // Restart: a near-full circle arc centered in the box, with the
        // arrowhead at the top pointing clockwise to the right.
        ShapePath {
            fillColor: "transparent"
            strokeColor: iconRoot.name === "restart" ? iconRoot.iconColor : "transparent"
            strokeWidth: 2
            startX: 18.1
            startY: 8.5
            PathArc {
                x: 14.4
                y: 5.4
                radiusX: 7
                radiusY: 7
                useLargeArc: true
                direction: PathArc.Clockwise
            }
        }
        ShapePath {
            fillColor: iconRoot.name === "restart" ? iconRoot.iconColor : "transparent"
            strokeWidth: 0
            startX: 17.4
            startY: 6.5
            PathLine { x: 14.5; y: 2.7 }
            PathLine { x: 12.7; y: 7.5 }
            PathLine { x: 17.4; y: 6.5 }
        }
    }
}
