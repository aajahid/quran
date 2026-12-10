import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 960
    height: 680
    minimumWidth: 640
    minimumHeight: 460
    visible: true
    title: "Quran"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    Shortcut { sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; onActivated: backend.togglePlay() }

    // The ayah with the selected number: the data is ordered by ayah id.
    property var selectedAyah: backend.hasData && backend.selectedAyahId >= 1
        && backend.selectedAyahId <= backend.ayahs.length ? backend.ayahs[backend.selectedAyahId - 1] : null

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // The list of ayahs: one pane on the left.
            Rectangle {
                Layout.preferredWidth: 320
                Layout.fillHeight: true
                ListView {
                    id: ayahList
                    objectName: "ayahList"
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true
                    model: backend.ayahs
                    spacing: 2
                    delegate: Rectangle {
                        id: ayahDelegate
                        required property var modelData
                        required property int index
                        width: ListView.view.width
                        height: 32
                        radius: Math.min(4, theme.radius)
                        color: ayahList.currentIndex === index ? theme.colors.selection : "transparent"

                        Label {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            verticalAlignment: Text.AlignVCenter
                            text: modelData.suraName + " " + modelData.aya
                        }

                        MouseArea {
                            anchors.fill: parent
                            preventStealing: true
                            onClicked: backend.selectAyah(modelData.id)
                        }
                    }
                }

                // An empty list shows a message, never a blank pane.
                Label {
                    anchors.centerIn: parent
                    visible: !backend.hasData
                    text: qsTr("Loading the Quran")
                    color: theme.colors.muted || theme.foreground
                }
            }

            // The selected ayah: one pane on the right.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 12

                    // The reciter, the play and pause, and the restart.
                    RowLayout {
                        spacing: 8

                        Label {
                            text: qsTr("Reciter")
                            color: theme.foreground
                        }
                        ComboBox {
                            id: reciterBox
                            objectName: "reciterBox"
                            model: backend.reciterNames
                            currentIndex: backend.reciterIndex
                            onCurrentIndexChanged: if (currentIndex >= 0) backend.setReciter(currentIndex)
                        }

                        Button {
                            id: playButton
                            objectName: "playButton"
                            text: backend.playing ? qsTr("Pause") : qsTr("Play")
                            highlighted: true
                            Material.roundedScale: theme.radius
                            focusPolicy: Qt.NoFocus
                            contentItem: Label {
                                text: playButton.text
                                font: playButton.font
                                color: theme.accentForeground
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: backend.togglePlay()
                        }

                        Button {
                            id: restartButton
                            objectName: "restartButton"
                            text: qsTr("Restart")
                            highlighted: true
                            Material.roundedScale: theme.radius
                            focusPolicy: Qt.NoFocus
                            contentItem: Label {
                                text: restartButton.text
                                font: restartButton.font
                                color: theme.accentForeground
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: backend.restart()
                        }
                    }

                    // The ayah: its number, the text, the translations,
                    // and the definitions.
                    Label {
                        Layout.fillWidth: true
                        objectName: "selectedAyahTitle"
                        text: selectedAyah ? selectedAyah.suraName + " " + selectedAyah.aya : ""
                        font.pixelSize: 24
                    }
                    Label {
                        Layout.fillWidth: true
                        text: selectedAyah ? selectedAyah.text : ""
                        wrapMode: Text.Wrap
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Translations")
                        font.bold: true
                    }
                    Repeater {
                        model: selectedAyah ? selectedAyah.translations : []
                        delegate: Label {
                            required property var modelData
                            Layout.fillWidth: true
                            text: modelData.source + ": " + modelData.text
                            wrapMode: Text.Wrap
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Definitions")
                        font.bold: true
                    }
                    Repeater {
                        model: selectedAyah ? selectedAyah.definitions : []
                        delegate: Label {
                            required property var modelData
                            Layout.fillWidth: true
                            text: modelData.source + ": " + modelData.text
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "Space", action: qsTr("Toggle play and pause") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 64
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
