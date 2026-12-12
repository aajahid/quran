import QtQuick
import Quickshell
import Quickshell.Io
import QtQuick.Layouts
import Quickshell.Services.Mpris
import qs.Commons
import qs.Commons as Commons
import qs.Ui

// The Quran player's bar widget: a center-bar icon showing whether a
// surah is playing, with a popup for the current ayah and the basic
// controls. Playback lives in the Quran app itself (its MPRIS player),
// so closing the app window to the bar keeps the sound going here.
BarWidget {
  id: root
  moduleName: "aaj.quran"
  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  readonly property var players: Mpris.players ? Mpris.players.values : []
  readonly property var player: findPlayer()
  readonly property bool playing: player ? player.isPlaying : false
  readonly property string title: player ? plain(player.trackTitle) : ""
  readonly property string artist: player ? plain(player.trackArtist) : ""
  // Arabic text of the current ayah, published by the app to the
  // runtime dir and shown in the popup.
  property string nowPlayingText: ""

  property bool popupOpen: false

  function findPlayer() {
    for (var i = 0; i < players.length; i++) {
      if (players[i] && players[i].desktopEntry === "quran")
        return players[i]
    }
    for (var j = 0; j < players.length; j++) {
      if (players[j] && players[j].identity === "Quran")
        return players[j]
    }
    return null
  }

  // Player metadata is ours (surah names and numbers), but strip anything
  // markup-shaped before it reaches a text sink anyway.
  function plain(value) {
    return String(value || "").replace(/<[^>]*>/g, " ").replace(/\s+/g, " ").trim()
  }

  function close() { popupOpen = false }

  function openApp() {
    popupOpen = false
    if (root.bar) root.bar.run("quran")
  }

  function togglePopup() { popupOpen = !popupOpen }

  // Explicit play and pause, not togglePlaying: the shell's toggle is
  // gated on its cached canPause, which lags until media has loaded.
  function actPlayPause() {
    if (!player) return
    if (root.playing) player.pause()
    else player.play()
  }

  function actNext() {
    if (player) player.next()
  }

  function actPrevious() {
    if (player) player.previous()
  }

  Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  WidgetButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    // play-circle while playing, pause-circle while paused, open book
    // while the app is not running at all.
    text: root.player ? (root.playing ? "\u{F040C}" : "\u{F03E5}") : "\u{F0B63}"
    active: root.playing
    tooltipText: root.player && root.title ? root.title : strings.t("tooltip")
    onPressed: function(mouseButton) {
      if (mouseButton === Qt.RightButton) {
        if (root.player && root.player.canTogglePlaying) root.actPlayPause()
      } else {
        root.popupOpen = !root.popupOpen
      }
    }
  }

  function readNowPlaying(content) {
    try {
      nowPlayingText = plain(JSON.parse(content).text || "")
    } catch (e) {
      nowPlayingText = ""
    }
  }

  FileView {
    id: nowPlayingFile
    path: (Quickshell.env("XDG_RUNTIME_DIR") || "/tmp") + "/quran-now-playing.json"
    watchChanges: true
    printErrors: false
    onFileChanged: reload()
    onLoaded: root.readNowPlaying(text())
    onLoadFailed: root.readNowPlaying("")
  }

  PopupCard {
    id: popup
    anchorItem: root
    bar: root.bar
    owner: root
    open: root.popupOpen
    contentWidth: popup.fittedContentWidth(Style.space(300))
    contentHeight: popup.fittedContentHeight(column.implicitHeight)

    Column {
      id: column
      width: parent.width
      spacing: Style.space(10)

      RowLayout {
        width: parent.width
        spacing: Style.space(8)

        Text {
          Layout.fillWidth: true
          textFormat: Text.PlainText
          text: strings.t("title")
          color: Commons.Color.popups.text
          font.family: Style.font.family
          font.pixelSize: Style.font.subtitle
          font.bold: true
        }

        // The expand corner: back to the full player window.
        Item {
          Layout.preferredWidth: Style.space(36)
          Layout.preferredHeight: Style.space(36)

          Text {
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: "\u{F0293}"
            color: Commons.Color.popups.text
            font.family: Style.font.family
            font.pixelSize: Style.font.icon
          }
          MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: root.openApp()
          }
        }
      }

      Row {
        width: parent.width
        spacing: Style.space(8)

        Text {
          textFormat: Text.PlainText
          text: "\u{F02FD}"
          color: Commons.Color.popups.text
          font.family: Style.font.family
          font.pixelSize: Style.font.icon
          anchors.top: parent.top
        }
        Column {
          width: parent.width - Style.space(24)
          spacing: Style.space(2)

          Text {
            width: parent.width
            textFormat: Text.PlainText
            text: root.player ? root.title : strings.t("notPlaying")
            color: Commons.Color.popups.text
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            wrapMode: Text.WordWrap
          }
          Text {
            visible: root.player !== null
            width: parent.width
            textFormat: Text.PlainText
            text: (root.artist ? root.artist + " · " : "") + (root.playing ? strings.t("playing") : strings.t("paused"))
            color: Qt.darker(Commons.Color.popups.text, 1.5)
            font.family: Style.font.family
            font.pixelSize: Style.font.caption
          }
        }
      }

      Text {
        visible: root.nowPlayingText !== ""
        width: parent.width
        textFormat: Text.PlainText
        text: root.nowPlayingText
        color: Commons.Color.popups.text
        font.family: Style.font.family
        font.pixelSize: Style.font.subtitle
        horizontalAlignment: Text.AlignRight
        wrapMode: Text.Wrap
        maximumLineCount: 6
        elide: Text.ElideRight
      }

      Item {
        visible: root.player !== null
        width: parent.width
        implicitHeight: controlsRow.implicitHeight

        Row {
          id: controlsRow
          anchors.centerIn: parent
          spacing: Style.space(8)

          Button {
            iconText: "\u{F04AE}"
            tooltipText: strings.t("previous")
            enabled: root.player !== null
            onClicked: root.actPrevious()
          }
          Button {
            iconText: root.playing ? "\u{F03E4}" : "\u{F040A}"
            tooltipText: root.playing ? strings.t("pause") : strings.t("play")
            enabled: root.player !== null
            onClicked: root.actPlayPause()
          }
          Button {
            iconText: "\u{F04AD}"
            tooltipText: strings.t("next")
            enabled: root.player !== null && root.player.canGoNext
            onClicked: root.actNext()
          }
        }
      }

      Button {
        visible: root.player === null
        width: parent.width
        text: strings.t("openApp")
        onClicked: root.openApp()
      }
    }
  }
}
