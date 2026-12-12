import QtQuick
import QtQuick.Effects

// A media glyph: a 256x256 antialiased PNG (see tools/generate_icons.cpp)
// colorized live to the theme color, so edges stay smooth at any size.
// All repeat modes share the two-arrows glyph; the badge text tells
// ayah (1) and continue (infinity) apart from plain surah repeat.
Item {
    id: iconRoot
    property string name: "play"
    property color iconColor: "white"
    implicitWidth: 24
    implicitHeight: 24

    function sourceFor(n) {
        return n.indexOf("repeat") === 0 ? "repeat" : n;
    }

    Image {
        anchors.fill: parent
        source: "icons/" + iconRoot.sourceFor(iconRoot.name) + ".png"
        fillMode: Image.PreserveAspectFit
        smooth: true
        layer.enabled: true
        layer.effect: MultiEffect {
            colorization: 1.0
            colorizationColor: iconRoot.iconColor
        }
    }

    Text {
        visible: iconRoot.name === "repeatAyah"
        anchors.centerIn: parent
        text: "1"
        font.pixelSize: 13
        font.bold: true
        color: iconRoot.iconColor
    }
    Text {
        visible: iconRoot.name === "repeatContinuous"
        anchors.centerIn: parent
        text: "\u221E"
        font.pixelSize: 13
        font.bold: true
        color: iconRoot.iconColor
    }
}
