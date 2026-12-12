# Quran

A desktop Quran app built with Qt 6 and QML: browse by surah, read ayahs with translation and transliteration, and play a whole surah through with a seekable progress bar.

![Quran app: surah list on the left, ayahs with transliteration, translation and definitions, and the player bar](screenshots/quran.png)

## Features

- Left navigation listing all 114 surahs, with a filter box matching English name, Arabic name, or surah number.
- Selecting a surah shows all its ayahs. Pressing Play runs the whole surah ayah by ayah and stops at the last ayah.
- Clicking an ayah expands it: full Arabic text, transliteration in English and in Bangla script, translation in English and Bangla, and definitions (English and Bangla tafsir).
- Transport bar with play/pause, previous, next, restart icon buttons, elapsed and total time, and a clickable seek slider for the current ayah.
- Reciter selection (Al-Husary, Abdul-Basit, Mishary Alafasy); audio streams from the Islamic Network CDN.
- "Minimize to bar" hides the window while playback continues. The app publishes an MPRIS player, so desktop media keys work.
- Single instance: launching again raises the existing window instead of opening a second player.
- Follows the Omarchy theme, colors, rounding, and language live where available, with built-in fallbacks elsewhere.

Keyboard shortcuts: `Space` toggles play and pause, `Ctrl+Left` and `Ctrl+Right` seek by 10 seconds, `?` shows the shortcut list, `Q` quits.

## Build and run

Requires CMake and Qt 6 (Core, Gui, Network, Qml, Quick, QuickControls2, DBus, Multimedia).

```sh
./bin/build
./bin/test
cmake --install build --prefix ~/.local
quran
```

The data file `quran.json` installs next to the binary, where the app looks for it.

For development, `./bin/reload` rebuilds, reinstalls, closes any running instance, and starts the new build. `./bin/reload --watch` repeats that whenever a source file changes.

## Omarchy bar widget

`omarchy/aaj.quran/` contains a bar widget for the Omarchy shell: a center-bar icon showing whether playback is running, with a popup holding the current ayah and Previous, Play/Pause, and Next controls, plus an expand button back to the full app.

![Quran playing in the Omarchy bar, coral icon beside the clock](screenshots/bar-playing.png)

![Quran popup in the Omarchy bar, showing the current ayah and playback controls](screenshots/bar-popup.png)

Copy it into place and add it to the center section:

```sh
cp -r omarchy/aaj.quran ~/.config/omarchy/plugins/
omarchy bar put aaj.quran --section center
```

## Data

`quran.json` bundles all 6236 ayahs. English translation is the Khattab (Clear Quran) rendering already in the bundle; the Bangla translation (Muhiuddin Khan), English transliteration, Bangla tafsir (Ahsanul Bayaan), and English tafsir (Tazkirul Quran) were fetched from the AlQuran Cloud and Quran.com APIs, and the Bangla-script transliteration is generated from the Arabic text. `tools/enrich_data.py` reproduces the enrichment. Audio is streamed per ayah from the Islamic Network CDN.

## License

MIT. See [LICENSE](LICENSE).
