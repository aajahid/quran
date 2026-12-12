#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class QuranTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void backendLoadsTheQuranData() {
        // The data file is next to the test binary, thanks to the build.
        Backend backend;
        backend.load();
        QTRY_VERIFY_WITH_TIMEOUT(backend.hasData(), 15000);
        // A restored last state may land anywhere; start from ayah 1.
        backend.selectAyah(1);
        backend.setReciter(0);
        backend.setRepeatMode(0);
        QCOMPARE(backend.ayahs().count(), 6236);
        QCOMPARE(backend.reciterNames().count(), 3);
        QCOMPARE(backend.selectedAyahId(), 1);
        backend.selectAyah(2);
        QCOMPARE(backend.selectedAyahId(), 2);
        backend.setReciter(1);
        QCOMPARE(backend.reciterIndex(), 1);

        // The surahs, and the ayahs of the selected one.
        QCOMPARE(backend.surahs().count(), 114);
        QCOMPARE(backend.surahs().first().value<QVariantMap>().value("ayahCount").toInt(), 7);
        QCOMPARE(backend.selectedSurahId(), 1);
        QCOMPARE(backend.surahAyahs().count(), 7);
        backend.selectSurah(2);
        QCOMPARE(backend.selectedSurahId(), 2);
        QCOMPARE(backend.surahAyahs().count(), 286);
        // Selecting a surah selects its first ayah.
        QCOMPARE(backend.selectedAyahId(), 8);
        backend.selectAyah(1);
        QCOMPARE(backend.selectedSurahId(), 1);
        QCOMPARE(backend.surahAyahs().count(), 7);

        // Seeking with nothing loaded is a no-op, not a crash.
        QCOMPARE(backend.positionMs(), 0);
        QCOMPARE(backend.durationMs(), 0);
        backend.seekBy(5000);
        QCOMPARE(backend.positionMs(), 0);

        // Repeat cycles off, surah, ayah, then continue-to-next-surah.
        QCOMPARE(backend.repeatMode(), 0);
        backend.cycleRepeatMode();
        QCOMPARE(backend.repeatMode(), 1);
        backend.cycleRepeatMode();
        QCOMPARE(backend.repeatMode(), 2);
        backend.cycleRepeatMode();
        QCOMPARE(backend.repeatMode(), 3);
        backend.cycleRepeatMode();
        QCOMPARE(backend.repeatMode(), 0);
        backend.setRepeatMode(2);
        QCOMPARE(backend.repeatMode(), 2);
        backend.setRepeatMode(99);
        QCOMPARE(backend.repeatMode(), 2);
        backend.setRepeatMode(0);

        // Arabic text size persists and clamps to a readable range.
        const int originalArabicSize = backend.arabicFontSize();
        QVERIFY(originalArabicSize >= 14 && originalArabicSize <= 56);
        backend.setArabicFontSize(32);
        QCOMPARE(backend.arabicFontSize(), 32);
        QCOMPARE(QSettings(QStringLiteral("aaj"), QStringLiteral("quran")).value(QStringLiteral("arabicFontSize")).toInt(), 32);
        backend.setArabicFontSize(999);
        QCOMPARE(backend.arabicFontSize(), 56);
        backend.setArabicFontSize(1);
        QCOMPARE(backend.arabicFontSize(), 14);
        backend.setArabicFontSize(originalArabicSize);

        // Display sections can be hidden and resized, persistently.
        {
            const bool origShowTransliteration = backend.showTransliteration();
            const int origTransliterationSize = backend.transliterationFontSize();
            const bool origShowTranslation = backend.showTranslation();
            const int origTranslationSize = backend.translationFontSize();
            const bool origShowDefinitions = backend.showDefinitions();
            const int origDefinitionsSize = backend.definitionsFontSize();
            const bool origShowEnglish = backend.showEnglish();
            const bool origShowBangla = backend.showBangla();
            backend.setShowTransliteration(false);
            QVERIFY(!backend.showTransliteration());
            QCOMPARE(QSettings(QStringLiteral("aaj"), QStringLiteral("quran")).value(QStringLiteral("showTransliteration")).toBool(), false);
            backend.setTransliterationFontSize(22);
            QCOMPARE(backend.transliterationFontSize(), 22);
            backend.setTransliterationFontSize(999);
            QCOMPARE(backend.transliterationFontSize(), 40);
            backend.setTranslationFontSize(18);
            QCOMPARE(backend.translationFontSize(), 18);
            QCOMPARE(QSettings(QStringLiteral("aaj"), QStringLiteral("quran")).value(QStringLiteral("translationFontSize")).toInt(), 18);
            backend.setShowDefinitions(false);
            QVERIFY(!backend.showDefinitions());
            backend.setDefinitionsFontSize(12);
            QCOMPARE(backend.definitionsFontSize(), 12);
            backend.setShowTransliteration(origShowTransliteration);
            backend.setTransliterationFontSize(origTransliterationSize);
            backend.setShowTranslation(origShowTranslation);
            backend.setTranslationFontSize(origTranslationSize);
            backend.setShowDefinitions(origShowDefinitions);
            backend.setDefinitionsFontSize(origDefinitionsSize);
            backend.setShowEnglish(false);
            QVERIFY(!backend.showEnglish());
            QCOMPARE(QSettings(QStringLiteral("aaj"), QStringLiteral("quran")).value(QStringLiteral("showEnglish")).toBool(), false);
            backend.setShowBangla(false);
            QVERIFY(!backend.showBangla());
            backend.setShowEnglish(origShowEnglish);
            backend.setShowBangla(origShowBangla);
        }

        // Last player state survives into a fresh Backend on load.
        {
            const QString savedCacheDir = QSettings(QStringLiteral("aaj"), QStringLiteral("quran"))
                                              .value(QStringLiteral("cacheDir")).toString();
            const bool hadCacheDir = QSettings(QStringLiteral("aaj"), QStringLiteral("quran"))
                                         .contains(QStringLiteral("cacheDir"));
            QTemporaryDir stateCacheDir;
            QVERIFY(stateCacheDir.isValid());
            backend.setCacheDir(stateCacheDir.path());
            backend.selectAyah(500);
            const int expectedSura = backend.selectedSurahId();
            backend.setReciter(2);
            backend.setRepeatMode(3);
            QCOMPARE(QSettings(QStringLiteral("aaj"), QStringLiteral("quran")).value(QStringLiteral("lastAyahId")).toInt(), 500);
            QCOMPARE(QSettings(QStringLiteral("aaj"), QStringLiteral("quran")).value(QStringLiteral("reciterIndex")).toInt(), 2);
            QCOMPARE(QSettings(QStringLiteral("aaj"), QStringLiteral("quran")).value(QStringLiteral("repeatMode")).toInt(), 3);
            Backend restored;
            restored.load();
            QCOMPARE(restored.selectedAyahId(), 500);
            QCOMPARE(restored.selectedSurahId(), expectedSura);
            QCOMPARE(restored.reciterIndex(), 2);
            QCOMPARE(restored.repeatMode(), 3);
            QCOMPARE(restored.cacheDir(), stateCacheDir.path());
            // The current ayah text is published for the bar popup.
            const QString nowPlayingPath = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)
                + QStringLiteral("/quran-now-playing.json");
            QFile nowPlayingFile(nowPlayingPath);
            QVERIFY(nowPlayingFile.open(QIODevice::ReadOnly));
            const QJsonObject nowPlaying = QJsonDocument::fromJson(nowPlayingFile.readAll()).object();
            QCOMPARE(nowPlaying.value(QStringLiteral("id")).toInt(), 500);
            QVERIFY(!nowPlaying.value(QStringLiteral("text")).toString().isEmpty());
            if (hadCacheDir)
                backend.setCacheDir(savedCacheDir);
            else
                backend.resetCacheDir();
            backend.setRepeatMode(0);
            backend.selectAyah(1);
        }

        // The audio cache: the folder can be shown, moved, and cleared,
        // and a moved folder is remembered across runs.
        const QString originalCacheDir = backend.cacheDir();
        QVERIFY(!originalCacheDir.isEmpty());
        QSettings settings(QStringLiteral("aaj"), QStringLiteral("quran"));
        const bool hadCacheDir = settings.contains(QStringLiteral("cacheDir"));
        const QString savedCacheDir = settings.value(QStringLiteral("cacheDir")).toString();
        QTemporaryDir cacheDir;
        QVERIFY(cacheDir.isValid());
        backend.setCacheDir(cacheDir.path());
        QCOMPARE(backend.cacheDir(), cacheDir.path());
        QCOMPARE(QSettings(QStringLiteral("aaj"), QStringLiteral("quran")).value(QStringLiteral("cacheDir")).toString(),
                 cacheDir.path());
        const QString cached = backend.cachedFilePath(1);
        QVERIFY(cached.startsWith(cacheDir.path()));
        QVERIFY(QDir().mkpath(QFileInfo(cached).absolutePath()));
        QVERIFY(write(cached, "fake mp3"));
        backend.clearCache();
        QVERIFY(!QFile::exists(cached));
        QCOMPARE(backend.cachedCount(), 0);
        QCOMPARE(backend.cacheSizeBytes(), 0);
        if (hadCacheDir)
            backend.setCacheDir(savedCacheDir);
        else
            backend.resetCacheDir();
        QCOMPARE(backend.cacheDir(), hadCacheDir ? savedCacheDir : originalCacheDir);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndShowsTheQuran() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend;
        backend.load();
        QTRY_VERIFY_WITH_TIMEOUT(backend.hasData(), 15000);

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // The surah navigation and the ayah list are there, the selected
        // surah is the first one, and the seek bar is in the player.
        auto *surahs = item(window->contentItem(), "surahList");
        QVERIFY(surahs);
        auto *list = item(window->contentItem(), "ayahList");
        QVERIFY(list);
        QVERIFY(window->findChild<QQuickItem *>("seekSlider"));
        QVERIFY(window->findChild<QQuickItem *>("playButton"));
        QVERIFY(window->findChild<QQuickItem *>("minimizeButton"));
        QVERIFY(window->findChild<QQuickItem *>("settingsButton"));
        QVERIFY(window->findChild<QQuickItem *>("repeatButton"));
        QVERIFY(window->findChild<QObject *>("settingsPopup"));
        QVERIFY(window->findChild<QQuickItem *>("arabicSizeSlider"));
        QVERIFY(window->findChild<QQuickItem *>("showTransliterationSwitch"));
        QVERIFY(window->findChild<QQuickItem *>("showEnglishSwitch"));
        QVERIFY(window->findChild<QQuickItem *>("showBanglaSwitch"));
        auto *transliterationSlider = window->findChild<QQuickItem *>("transliterationSizeSlider");
        QVERIFY(transliterationSlider);
        auto *surahTitle = window->findChild<QQuickItem *>("selectedSurahTitle");
        QVERIFY(surahTitle);
        const QVariantMap selectedSurah = backend.surahs().at(backend.selectedSurahId() - 1).value<QVariantMap>();
        QCOMPARE(surahTitle->property("text").toString(),
                 selectedSurah.value("id").toString() + ". " + selectedSurah.value("name").toString() + "  "
                     + selectedSurah.value("nameAr").toString());

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));

        // The size slider follows its section's toggle (checked with the
        // settings popup open, where visibility is meaningful).
        auto *settingsPopup = window->findChild<QObject *>("settingsPopup");
        backend.setShowTransliteration(true);
        QMetaObject::invokeMethod(settingsPopup, "open");
        QTRY_VERIFY(transliterationSlider->property("visible").toBool());
        backend.setShowTransliteration(false);
        QTRY_VERIFY(!transliterationSlider->property("visible").toBool());
        backend.setShowTransliteration(true);
        QMetaObject::invokeMethod(settingsPopup, "close");
        QTRY_VERIFY(!settingsPopup->property("opened").toBool());
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(QuranTests)
#include "quran_tests.moc"
