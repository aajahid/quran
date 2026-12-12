import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Dialogs

ApplicationWindow {
    id: win
    width: 1100
    height: 720
    minimumWidth: 800
    minimumHeight: 520
    visible: true
    title: "Quran"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    // The ayah whose card is open. -1 leaves every card closed.
    property int expandedAyahId: backend.selectedAyahId

    // The surahs the filter box passes: by name, Arabic name, or number.
    readonly property var filteredSurahs: {
        var query = surahFilter.text.trim().toLowerCase();
        if (!query)
            return backend.surahs;
        return backend.surahs.filter(function (surah) {
            return surah.name.toLowerCase().indexOf(query) >= 0
                || surah.nameAr.indexOf(surahFilter.text.trim()) >= 0
                || String(surah.id).indexOf(query) === 0;
        });
    }

    readonly property var selectedSurah: {
        for (var i = 0; i < backend.surahs.length; ++i)
            if (backend.surahs[i].id === backend.selectedSurahId)
                return backend.surahs[i];
        return null;
    }

    function formatTime(ms) {
        var seconds = Math.max(0, Math.floor(ms / 1000));
        var minutes = Math.floor(seconds / 60);
        var rest = seconds % 60;
        return minutes + ":" + (rest < 10 ? "0" : "") + rest;
    }

    function formatBytes(bytes) {
        var units = ["B", "KB", "MB", "GB"];
        var value = Math.max(0, bytes);
        var unit = 0;
        while (value >= 1024 && unit < units.length - 1) {
            value /= 1024;
            ++unit;
        }
        return (unit === 0 ? Math.round(value) : value.toFixed(1)) + " " + units[unit];
    }

    function repeatIconName() {
        switch (backend.repeatMode) {
        case 1:
            return "repeatSurah";
        case 2:
            return "repeatAyah";
        case 3:
            return "repeatContinuous";
        default:
            return "repeatOff";
        }
    }

    function repeatLabel() {
        switch (backend.repeatMode) {
        case 1:
            return qsTr("Repeat surah");
        case 2:
            return qsTr("Repeat ayah");
        case 3:
            return qsTr("Continue to next surah");
        default:
            return qsTr("Repeat off");
        }
    }

    function languageName(source) {
        if (source.indexOf("bn") === 0)
            return qsTr("Bangla");
        return qsTr("English");
    }

    // Entries show only in languages enabled in Settings.
    function visibleEntries(entries) {
        return (entries || []).filter(function (entry) {
            return entry.source.indexOf("bn") === 0 ? backend.showBangla : backend.showEnglish;
        });
    }

    // Definitions show in English and Bangla only: a lay reader gains
    // nothing from the Arabic tafsir, so Arabic sources stay out.
    function visibleDefinitions(definitions) {
        var kept = (definitions || []).filter(function (definition) {
            var english = definition.source.indexOf("en") === 0;
            var bangla = definition.source.indexOf("bn") === 0;
            return (english && backend.showEnglish) || (bangla && backend.showBangla);
        });
        kept.sort(function (a, b) {
            return (a.source.indexOf("en") === 0 ? 0 : 1) - (b.source.indexOf("en") === 0 ? 0 : 1);
        });
        return kept;
    }

    function indexOfAyah(id) {
        for (var i = 0; i < backend.surahAyahs.length; ++i)
            if (backend.surahAyahs[i].id === id)
                return i;
        return -1;
    }

    // While a surah plays through, the open card follows the ayah heard.
    Connections {
        target: backend
        function onSelectedAyahIdChanged() {
            win.expandedAyahId = backend.selectedAyahId;
            var at = win.indexOfAyah(backend.selectedAyahId);
            if (at >= 0)
                ayahList.positionViewAtIndex(at, ListView.Visible);
        }
        function onSelectedSurahIdChanged() {
            for (var i = 0; i < win.filteredSurahs.length; ++i) {
                if (win.filteredSurahs[i].id === backend.selectedSurahId) {
                    surahList.positionViewAtIndex(i, ListView.Visible);
                    break;
                }
            }
        }
    }

    Shortcut {
        sequence: "?"
        enabled: !surahFilter.activeFocus
        onActivated: help.opened ? help.close() : help.open()
    }
    Shortcut {
        sequence: "Q"
        enabled: !surahFilter.activeFocus
        onActivated: Qt.quit()
    }
    Shortcut {
        sequence: "Space"
        enabled: !surahFilter.activeFocus
        onActivated: backend.togglePlay()
    }
    Shortcut {
        sequence: "Ctrl+Left"
        enabled: !surahFilter.activeFocus
        onActivated: backend.seekBy(-10000)
    }
    Shortcut {
        sequence: "Ctrl+Right"
        enabled: !surahFilter.activeFocus
        onActivated: backend.seekBy(10000)
    }
    Shortcut {
        sequence: "Ctrl+,"
        enabled: !surahFilter.activeFocus
        onActivated: settingsPopup.opened ? settingsPopup.close() : settingsPopup.open()
    }
    Shortcut {
        sequence: "R"
        enabled: !surahFilter.activeFocus && !cachePathField.activeFocus
        onActivated: backend.cycleRepeatMode()
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // Left navigation: the surahs, filterable.
            Rectangle {
                Layout.preferredWidth: 300
                Layout.fillHeight: true
                color: theme.background

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 8

                    Label {
                        text: qsTr("Surahs")
                        font.pixelSize: 18
                        font.bold: true
                    }
                    TextField {
                        id: surahFilter
                        objectName: "surahFilter"
                        Layout.fillWidth: true
                        placeholderText: qsTr("Filter surahs")
                    }
                    ListView {
                        id: surahList
                        objectName: "surahList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: win.filteredSurahs
                        spacing: 2
                        delegate: Rectangle {
                            required property var modelData
                            required property int index
                            width: ListView.view.width
                            height: 54
                            radius: Math.min(4, theme.radius)
                            color: backend.selectedSurahId === modelData.id ? theme.colors.selection
                                : (surahHover.hovered ? Qt.alpha(theme.colors.selection, 0.45) : "transparent")
                            clip: true

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 6
                                spacing: 10

                                Rectangle {
                                    Layout.preferredWidth: 30
                                    Layout.preferredHeight: 30
                                    radius: 15
                                    color: "transparent"
                                    border.color: theme.colors.selection
                                    Label {
                                        anchors.centerIn: parent
                                        text: modelData.id
                                        font.pixelSize: 12
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 20
                                        text: modelData.name
                                        font.pixelSize: 15
                                        verticalAlignment: Text.AlignVCenter
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        Layout.preferredHeight: 15
                                        text: modelData.ayahCount + " " + qsTr("Ayahs")
                                        font.pixelSize: 11
                                        verticalAlignment: Text.AlignVCenter
                                        color: theme.colors.muted || theme.foreground
                                    }
                                }
                                Label {
                                    text: modelData.nameAr
                                    horizontalAlignment: Text.AlignRight
                                }
                            }

                            MouseArea {
                                id: surahHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                preventStealing: true
                                onClicked: backend.selectSurah(modelData.id)
                            }
                        }
                    }
                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        visible: surahList.count === 0 && backend.hasData
                        text: qsTr("No surahs match")
                        color: theme.colors.muted || theme.foreground
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: !backend.hasData
                    text: qsTr("Loading the Quran")
                    color: theme.colors.muted || theme.foreground
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: theme.colors.selection
            }

            // The selected surah: its ayahs, and the player under them.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: theme.background

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        ColumnLayout {
                            spacing: 0
                            Label {
                                objectName: "selectedSurahTitle"
                                text: win.selectedSurah ? win.selectedSurah.id + ". " + win.selectedSurah.name + "  " + win.selectedSurah.nameAr : ""
                                font.pixelSize: 24
                                font.bold: true
                            }
                            Label {
                                text: backend.surahAyahs.length + " " + qsTr("Ayahs")
                                color: theme.colors.muted || theme.foreground
                            }
                        }
                        Item { Layout.fillWidth: true }
                        Button {
                            objectName: "settingsButton"
                            Layout.preferredWidth: 40
                            Layout.preferredHeight: 40
                            implicitWidth: 40
                            implicitHeight: 40
                            leftPadding: 8
                            rightPadding: 8
                            topPadding: 8
                            bottomPadding: 8
                            focusPolicy: Qt.NoFocus
                            Accessible.name: qsTr("Settings")
                            ToolTip.text: qsTr("Settings")
                            ToolTip.visible: hovered
                            ToolTip.delay: 300
                            contentItem: MediaIcon {
                                name: "settings"
                                iconColor: theme.foreground
                            }
                            onClicked: settingsPopup.open()
                        }
                        Button {
                            objectName: "minimizeButton"
                            Layout.preferredWidth: 40
                            Layout.preferredHeight: 40
                            implicitWidth: 40
                            implicitHeight: 40
                            leftPadding: 8
                            rightPadding: 8
                            topPadding: 8
                            bottomPadding: 8
                            focusPolicy: Qt.NoFocus
                            Accessible.name: qsTr("Minimize to bar")
                            ToolTip.text: qsTr("Minimize to bar")
                            ToolTip.visible: hovered
                            ToolTip.delay: 300
                            contentItem: MediaIcon {
                                name: "minimize"
                                iconColor: theme.foreground
                            }
                            onClicked: win.hide()
                        }
                        Label { text: qsTr("Reciter") }
                        ComboBox {
                            id: reciterBox
                            objectName: "reciterBox"
                            Layout.preferredWidth: 190
                            model: backend.reciterNames
                            currentIndex: backend.reciterIndex
                            onCurrentIndexChanged: if (currentIndex >= 0) backend.setReciter(currentIndex)
                        }
                    }

                    // The player: play or pause the surah, step between
                    // ayahs, and seek on the progress bar.
                    Rectangle {
                        objectName: "transportBar"
                        Layout.fillWidth: true
                        radius: Math.min(4, theme.radius)
                        color: theme.colors.selection
                        implicitHeight: transportRow.implicitHeight + 16

                        RowLayout {
                            id: transportRow
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 8

                            Button {
                                id: playButton
                                objectName: "playButton"
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                implicitWidth: 40
                                implicitHeight: 40
                                leftPadding: 8
                                rightPadding: 8
                                topPadding: 8
                                bottomPadding: 8
                                focusPolicy: Qt.NoFocus
                                Accessible.name: backend.playing ? qsTr("Pause") : qsTr("Play")
                                ToolTip.text: backend.playing ? qsTr("Pause") : qsTr("Play")
                                ToolTip.visible: hovered
                                ToolTip.delay: 300
                                contentItem: MediaIcon {
                                    name: backend.playing ? "pause" : "play"
                                    iconColor: theme.foreground
                                }
                                onClicked: backend.togglePlay()
                            }
                            Button {
                                objectName: "previousButton"
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                implicitWidth: 40
                                implicitHeight: 40
                                leftPadding: 8
                                rightPadding: 8
                                topPadding: 8
                                bottomPadding: 8
                                focusPolicy: Qt.NoFocus
                                Accessible.name: qsTr("Previous")
                                ToolTip.text: qsTr("Previous")
                                ToolTip.visible: hovered
                                ToolTip.delay: 300
                                contentItem: MediaIcon {
                                    name: "previous"
                                    iconColor: theme.foreground
                                }
                                onClicked: backend.previousAyah()
                            }
                            Button {
                                objectName: "nextButton"
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                implicitWidth: 40
                                implicitHeight: 40
                                leftPadding: 8
                                rightPadding: 8
                                topPadding: 8
                                bottomPadding: 8
                                focusPolicy: Qt.NoFocus
                                Accessible.name: qsTr("Next")
                                ToolTip.text: qsTr("Next")
                                ToolTip.visible: hovered
                                ToolTip.delay: 300
                                contentItem: MediaIcon {
                                    name: "next"
                                    iconColor: theme.foreground
                                }
                                onClicked: backend.nextAyah()
                            }
                            Button {
                                id: restartButton
                                objectName: "restartButton"
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                implicitWidth: 40
                                implicitHeight: 40
                                leftPadding: 8
                                rightPadding: 8
                                topPadding: 8
                                bottomPadding: 8
                                focusPolicy: Qt.NoFocus
                                Accessible.name: qsTr("Restart")
                                ToolTip.text: qsTr("Restart")
                                ToolTip.visible: hovered
                                ToolTip.delay: 300
                                contentItem: MediaIcon {
                                    name: "restart"
                                    iconColor: theme.foreground
                                }
                                onClicked: backend.restart()
                            }
                            Button {
                                objectName: "repeatButton"
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                implicitWidth: 40
                                implicitHeight: 40
                                leftPadding: 8
                                rightPadding: 8
                                topPadding: 8
                                bottomPadding: 8
                                focusPolicy: Qt.NoFocus
                                Accessible.name: win.repeatLabel()
                                ToolTip.text: win.repeatLabel()
                                ToolTip.visible: hovered
                                ToolTip.delay: 300
                                contentItem: MediaIcon {
                                    name: win.repeatIconName()
                                    iconColor: backend.repeatMode === 0 ? theme.foreground : theme.accent
                                }
                                onClicked: backend.cycleRepeatMode()
                            }

                            Label {
                                visible: backend.downloading
                                text: qsTr("Downloading")
                                color: theme.colors.muted || theme.foreground
                            }
                            Label {
                                objectName: "positionLabel"
                                text: win.formatTime(backend.positionMs)
                            }
                            Slider {
                                id: seekSlider
                                objectName: "seekSlider"
                                Layout.fillWidth: true
                                from: 0
                                to: Math.max(0, backend.durationMs)
                                value: backend.positionMs
                                onMoved: backend.seekTo(Math.round(value))
                                onPressedChanged: if (!pressed) backend.seekTo(Math.round(value))
                            }
                            Label {
                                objectName: "durationLabel"
                                text: win.formatTime(backend.durationMs)
                            }
                        }
                    }

                    // The surah's ayahs: click a card to open it.
                    ListView {
                        id: ayahList
                        objectName: "ayahList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: backend.surahAyahs
                        spacing: 8
                        // A restored ayah deep in its surah starts in view.
                        Component.onCompleted: {
                            var at = win.indexOfAyah(win.expandedAyahId);
                            if (at > 0)
                                positionViewAtIndex(at, ListView.Begin);
                        }
                        delegate: Item {
                            id: ayahCard
                            required property var modelData
                            required property int index
                            width: ListView.view.width
                            height: card.implicitHeight
                            readonly property bool expanded: win.expandedAyahId === modelData.id
                            readonly property bool current: backend.selectedAyahId === modelData.id

                            Rectangle {
                                id: card
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                radius: Math.min(4, theme.radius)
                                color: ayahCard.current ? theme.colors.selection
                                    : (ayahHeaderHover.hovered ? Qt.alpha(theme.colors.selection, 0.35) : "transparent")
                                border.color: ayahCard.expanded ? theme.colors.selection : "transparent"
                                implicitHeight: cardColumn.implicitHeight + 24

                                ColumnLayout {
                                    id: cardColumn
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 12
                                    spacing: 8

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 40
                                        color: "transparent"

                                        RowLayout {
                                            anchors.fill: parent
                                            spacing: 10

                                            Rectangle {
                                                Layout.preferredWidth: 32
                                                Layout.preferredHeight: 32
                                                radius: 16
                                                color: ayahCard.current ? theme.accent : "transparent"
                                                border.color: theme.colors.selection
                                                Label {
                                                    anchors.centerIn: parent
                                                    text: modelData.aya
                                                    font.pixelSize: 13
                                                    color: ayahCard.current ? theme.accentForeground : theme.foreground
                                                }
                                            }
                                            Label {
                                                Layout.fillWidth: true
                                                visible: !ayahCard.expanded
                                                text: modelData.text
                                                font.pixelSize: Math.round(backend.arabicFontSize * 0.85)
                                                elide: Text.ElideRight
                                                maximumLineCount: 1
                                                horizontalAlignment: Text.AlignRight
                                            }
                                            Label {
                                                visible: ayahCard.current && backend.playing
                                                text: qsTr("Playing")
                                                font.bold: true
                                                color: theme.accent
                                            }
                                            Label {
                                                text: ayahCard.expanded ? "▾" : "▸"
                                                color: ayahHeaderHover.hovered ? theme.accent : (theme.colors.muted || theme.foreground)
                                            }
                                        }

                                        MouseArea {
                                            id: ayahHeaderHover
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            preventStealing: true
                                            onClicked: {
                                                if (ayahCard.expanded)
                                                    win.expandedAyahId = -1;
                                                else {
                                                    win.expandedAyahId = modelData.id;
                                                    backend.selectAyah(modelData.id);
                                                }
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        visible: ayahCard.expanded
                                        spacing: 8

                                        Label {
                                            Layout.fillWidth: true
                                            text: modelData.text
                                            wrapMode: Text.Wrap
                                            horizontalAlignment: Text.AlignRight
                                            font.pixelSize: backend.arabicFontSize
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            visible: backend.showTransliteration && win.visibleEntries(modelData.transliterations).length > 0
                                            text: qsTr("Transliteration")
                                            font.bold: true
                                        }
                                        Repeater {
                                            model: backend.showTransliteration ? win.visibleEntries(modelData.transliterations) : []
                                            delegate: Label {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                text: win.languageName(modelData.source) + ": " + modelData.text
                                                font.pixelSize: backend.transliterationFontSize
                                                wrapMode: Text.Wrap
                                            }
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            visible: backend.showTranslation && win.visibleEntries(modelData.translations).length > 0
                                            text: qsTr("Translation")
                                            font.bold: true
                                        }
                                        Repeater {
                                            model: backend.showTranslation ? win.visibleEntries(modelData.translations) : []
                                            delegate: Label {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                text: win.languageName(modelData.source) + ": " + modelData.text
                                                font.pixelSize: backend.translationFontSize
                                                wrapMode: Text.Wrap
                                            }
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            visible: backend.showDefinitions && win.visibleDefinitions(modelData.definitions).length > 0
                                            text: qsTr("Definitions")
                                            font.bold: true
                                        }
                                        Repeater {
                                            model: backend.showDefinitions ? win.visibleDefinitions(modelData.definitions) : []
                                            delegate: Label {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                text: win.languageName(modelData.source) + ": " + modelData.text
                                                font.pixelSize: backend.definitionsFontSize
                                                wrapMode: Text.Wrap
                                            }
                                        }

                                        Button {
                                            objectName: "playAyahButton"
                                            Layout.preferredWidth: 40
                                            Layout.preferredHeight: 40
                                            implicitWidth: 40
                                            implicitHeight: 40
                                            leftPadding: 8
                                            rightPadding: 8
                                            topPadding: 8
                                            bottomPadding: 8
                                            focusPolicy: Qt.NoFocus
                                            Accessible.name: qsTr("Play from here")
                                            ToolTip.text: qsTr("Play from here")
                                            ToolTip.visible: hovered
                                            ToolTip.delay: 300
                                            contentItem: MediaIcon {
                                                name: "play"
                                                iconColor: theme.foreground
                                            }
                                            onClicked: backend.playFromAyah(modelData.id)
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        Layout.alignment: Qt.AlignCenter
                        visible: !backend.hasData
                        text: qsTr("Loading the Quran")
                        color: theme.colors.muted || theme.foreground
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
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "Space", action: qsTr("Toggle play and pause") },
                    { keys: "Ctrl+Left", action: qsTr("Seek back 10 seconds") },
                    { keys: "Ctrl+Right", action: qsTr("Seek forward 10 seconds") },
                    { keys: "Ctrl+,", action: qsTr("Open settings") },
                    { keys: "R", action: qsTr("Cycle repeat mode") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 96
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
    Popup {
        id: settingsPopup
        objectName: "settingsPopup"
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
            spacing: 10
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                text: qsTr("Settings")
                font.pixelSize: 20
                font.bold: true
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Audio cache")
                font.bold: true
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 520
                spacing: 8

                Label {
                    Layout.preferredWidth: 150
                    text: qsTr("Cache folder")
                }
                TextField {
                    id: cachePathField
                    objectName: "cacheDirField"
                    Layout.fillWidth: true
                    text: backend.cacheDir
                    onEditingFinished: backend.setCacheDir(text)
                }
                Button {
                    objectName: "browseCacheButton"
                    text: qsTr("Browse")
                    focusPolicy: Qt.NoFocus
                    onClicked: folderDialog.open()
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }
                Button {
                    objectName: "openCacheButton"
                    text: qsTr("Open folder")
                    focusPolicy: Qt.NoFocus
                    onClicked: backend.openCacheDir()
                }
                Button {
                    objectName: "resetCacheButton"
                    text: qsTr("Reset to default")
                    focusPolicy: Qt.NoFocus
                    onClicked: backend.resetCacheDir()
                }
                Button {
                    objectName: "clearCacheButton"
                    text: qsTr("Clear cache")
                    focusPolicy: Qt.NoFocus
                    onClicked: backend.clearCache()
                }
            }
            Label {
                Layout.fillWidth: true
                text: backend.cachedCount + " " + qsTr("cached ayahs") + " · " + win.formatBytes(backend.cacheSizeBytes)
                color: theme.colors.muted || theme.foreground
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.preferredWidth: 150
                    text: qsTr("Arabic text")
                    font.bold: true
                }
                Slider {
                    id: arabicSizeSlider
                    objectName: "arabicSizeSlider"
                    Layout.fillWidth: true
                    from: 14
                    to: 56
                    stepSize: 2
                    value: backend.arabicFontSize
                    onMoved: backend.setArabicFontSize(Math.round(value))
                    onPressedChanged: if (!pressed) backend.setArabicFontSize(Math.round(value))
                }
                Label {
                    objectName: "arabicSizeLabel"
                    Layout.preferredWidth: 44
                    horizontalAlignment: Text.AlignRight
                    text: backend.arabicFontSize + "px"
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Show English")
                    font.bold: true
                }
                Switch {
                    id: showEnglishSwitch
                    objectName: "showEnglishSwitch"
                    checked: backend.showEnglish
                    onToggled: backend.setShowEnglish(checked)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Show Bangla")
                    font.bold: true
                }
                Switch {
                    id: showBanglaSwitch
                    objectName: "showBanglaSwitch"
                    checked: backend.showBangla
                    onToggled: backend.setShowBangla(checked)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Transliteration")
                    font.bold: true
                }
                Switch {
                    id: showTransliterationSwitch
                    objectName: "showTransliterationSwitch"
                    checked: backend.showTransliteration
                    onToggled: backend.setShowTransliteration(checked)
                }
            }
            RowLayout {
                visible: backend.showTransliteration
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.preferredWidth: 150
                    text: qsTr("Font size")
                    color: theme.colors.muted || theme.foreground
                }
                Slider {
                    id: transliterationSizeSlider
                    objectName: "transliterationSizeSlider"
                    visible: backend.showTransliteration
                    Layout.fillWidth: true
                    from: 10
                    to: 40
                    stepSize: 1
                    value: backend.transliterationFontSize
                    onMoved: backend.setTransliterationFontSize(Math.round(value))
                    onPressedChanged: if (!pressed) backend.setTransliterationFontSize(Math.round(value))
                }
                Label {
                    objectName: "transliterationSizeLabel"
                    visible: backend.showTransliteration
                    Layout.preferredWidth: 44
                    horizontalAlignment: Text.AlignRight
                    text: backend.transliterationFontSize + "px"
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Translation")
                    font.bold: true
                }
                Switch {
                    id: showTranslationSwitch
                    objectName: "showTranslationSwitch"
                    checked: backend.showTranslation
                    onToggled: backend.setShowTranslation(checked)
                }
            }
            RowLayout {
                visible: backend.showTranslation
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.preferredWidth: 150
                    text: qsTr("Font size")
                    color: theme.colors.muted || theme.foreground
                }
                Slider {
                    id: translationSizeSlider
                    objectName: "translationSizeSlider"
                    visible: backend.showTranslation
                    Layout.fillWidth: true
                    from: 10
                    to: 40
                    stepSize: 1
                    value: backend.translationFontSize
                    onMoved: backend.setTranslationFontSize(Math.round(value))
                    onPressedChanged: if (!pressed) backend.setTranslationFontSize(Math.round(value))
                }
                Label {
                    objectName: "translationSizeLabel"
                    visible: backend.showTranslation
                    Layout.preferredWidth: 44
                    horizontalAlignment: Text.AlignRight
                    text: backend.translationFontSize + "px"
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Definitions")
                    font.bold: true
                }
                Switch {
                    id: showDefinitionsSwitch
                    objectName: "showDefinitionsSwitch"
                    checked: backend.showDefinitions
                    onToggled: backend.setShowDefinitions(checked)
                }
            }
            RowLayout {
                visible: backend.showDefinitions
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.preferredWidth: 150
                    text: qsTr("Font size")
                    color: theme.colors.muted || theme.foreground
                }
                Slider {
                    id: definitionsSizeSlider
                    objectName: "definitionsSizeSlider"
                    visible: backend.showDefinitions
                    Layout.fillWidth: true
                    from: 10
                    to: 40
                    stepSize: 1
                    value: backend.definitionsFontSize
                    onMoved: backend.setDefinitionsFontSize(Math.round(value))
                    onPressedChanged: if (!pressed) backend.setDefinitionsFontSize(Math.round(value))
                }
                Label {
                    objectName: "definitionsSizeLabel"
                    visible: backend.showDefinitions
                    Layout.preferredWidth: 44
                    horizontalAlignment: Text.AlignRight
                    text: backend.definitionsFontSize + "px"
                }
            }

            Button {
                objectName: "closeSettingsButton"
                Layout.alignment: Qt.AlignRight
                text: qsTr("Close")
                highlighted: true
                Material.roundedScale: theme.radius
                focusPolicy: Qt.NoFocus
                onClicked: settingsPopup.close()
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Choose cache folder")
        onAccepted: backend.setCacheDir(folderDialog.selectedFolder.toLocalFile())
    }

}
