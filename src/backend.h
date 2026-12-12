#pragma once

#include <QFileInfo>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariant>

class QMediaPlayer;
class QAudioOutput;
class QNetworkAccessManager;
class QSettings;
class QNetworkReply;

// The app's state and work: the Quran data (surahs, ayahs, reciters), the
// selected surah and ayah, and the playback of a whole surah ayah by ayah
// from the selected reciter, with seek within the current ayah. Audio
// downloads into a persistent cache directory and plays from there on
// later runs; the directory is shown and changed in Settings.
// A value QML shows is a property with a NOTIFY signal, never a getter.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hasData READ hasData NOTIFY hasDataChanged)
    Q_PROPERTY(QVariantList surahs READ surahs NOTIFY surahsChanged)
    Q_PROPERTY(int selectedSurahId READ selectedSurahId NOTIFY selectedSurahIdChanged)
    Q_PROPERTY(QVariantList surahAyahs READ surahAyahs NOTIFY surahAyahsChanged)
    Q_PROPERTY(QVariantList ayahs READ ayahs NOTIFY ayahsChanged)
    Q_PROPERTY(int selectedAyahId READ selectedAyahId NOTIFY selectedAyahIdChanged)
    Q_PROPERTY(QStringList reciterNames READ reciterNames NOTIFY reciterNamesChanged)
    Q_PROPERTY(int reciterIndex READ reciterIndex NOTIFY reciterIndexChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY positionMsChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY durationMsChanged)
    Q_PROPERTY(QString cacheDir READ cacheDir NOTIFY cacheDirChanged)
    Q_PROPERTY(qint64 cacheSizeBytes READ cacheSizeBytes NOTIFY cacheInfoChanged)
    Q_PROPERTY(int cachedCount READ cachedCount NOTIFY cacheInfoChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY downloadingChanged)
    Q_PROPERTY(int arabicFontSize READ arabicFontSize NOTIFY arabicFontSizeChanged)
    Q_PROPERTY(bool showTransliteration READ showTransliteration NOTIFY showTransliterationChanged)
    Q_PROPERTY(int transliterationFontSize READ transliterationFontSize NOTIFY transliterationFontSizeChanged)
    Q_PROPERTY(bool showTranslation READ showTranslation NOTIFY showTranslationChanged)
    Q_PROPERTY(int translationFontSize READ translationFontSize NOTIFY translationFontSizeChanged)
    Q_PROPERTY(bool showDefinitions READ showDefinitions NOTIFY showDefinitionsChanged)
    Q_PROPERTY(int definitionsFontSize READ definitionsFontSize NOTIFY definitionsFontSizeChanged)
    Q_PROPERTY(bool showEnglish READ showEnglish NOTIFY showEnglishChanged)
    Q_PROPERTY(bool showBangla READ showBangla NOTIFY showBanglaChanged)
    // Repeat cycle: 0 off, 1 repeat surah, 2 repeat ayah, 3 keep reading
    // into the next surah (wrapping after the last one).
    Q_PROPERTY(int repeatMode READ repeatMode NOTIFY repeatModeChanged)

public:
    // The data file is next to the executable by default.
    explicit Backend(const QString &dataPath = {}, QObject *parent = nullptr);
    ~Backend() override;

    // Reads the data file on a worker thread, so the window opens at once.
    void load();

    bool hasData() const;
    QVariantList surahs() const;
    int selectedSurahId() const;
    QVariantList surahAyahs() const;
    QVariantList ayahs() const;
    int selectedAyahId() const;
    QStringList reciterNames() const;
    int reciterIndex() const;
    bool playing() const;
    qint64 positionMs() const;
    qint64 durationMs() const;
    QString cacheDir() const;
    qint64 cacheSizeBytes() const;
    int cachedCount() const;
    bool downloading() const;
    int arabicFontSize() const;
    bool showTransliteration() const;
    int transliterationFontSize() const;
    bool showTranslation() const;
    int translationFontSize() const;
    bool showDefinitions() const;
    int definitionsFontSize() const;
    bool showEnglish() const;
    bool showBangla() const;
    int repeatMode() const;

    Q_INVOKABLE void selectSurah(int id);
    Q_INVOKABLE void selectAyah(int id);
    Q_INVOKABLE void setReciter(int index);
    Q_INVOKABLE void play();
    Q_INVOKABLE void playSurah();
    Q_INVOKABLE void playFromAyah(int id);
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void restart();
    Q_INVOKABLE void seekTo(qint64 positionMs);
    Q_INVOKABLE void seekBy(qint64 deltaMs);
    Q_INVOKABLE void nextAyah();
    Q_INVOKABLE void previousAyah();
    // The cache file an ayah of the current reciter lives (or would live) at.
    Q_INVOKABLE QString cachedFilePath(int ayahId) const;
    Q_INVOKABLE void setCacheDir(const QString &path);
    Q_INVOKABLE void resetCacheDir();
    Q_INVOKABLE void openCacheDir();
    Q_INVOKABLE void clearCache();
    Q_INVOKABLE void setArabicFontSize(int size);
    Q_INVOKABLE void setShowTransliteration(bool show);
    Q_INVOKABLE void setTransliterationFontSize(int size);
    Q_INVOKABLE void setShowTranslation(bool show);
    Q_INVOKABLE void setTranslationFontSize(int size);
    Q_INVOKABLE void setShowDefinitions(bool show);
    Q_INVOKABLE void setDefinitionsFontSize(int size);
    Q_INVOKABLE void setShowEnglish(bool show);
    Q_INVOKABLE void setShowBangla(bool show);
    Q_INVOKABLE void setRepeatMode(int mode);
    Q_INVOKABLE void cycleRepeatMode();

signals:
    void hasDataChanged();
    void surahsChanged();
    void selectedSurahIdChanged();
    void surahAyahsChanged();
    void ayahsChanged();
    void selectedAyahIdChanged();
    void reciterNamesChanged();
    void reciterIndexChanged();
    void playingChanged();
    void positionMsChanged();
    void durationMsChanged();
    void cacheDirChanged();
    void cacheInfoChanged();
    void downloadingChanged();
    void arabicFontSizeChanged();
    void showTransliterationChanged();
    void transliterationFontSizeChanged();
    void showTranslationChanged();
    void translationFontSizeChanged();
    void showDefinitionsChanged();
    void definitionsFontSizeChanged();
    void showEnglishChanged();
    void showBanglaChanged();
    void repeatModeChanged();

private:
    // Data, in the shape the QML shows: each surah is a map with id, name,
    // nameAr and ayahCount; each ayah is a map with id, sura, aya, suraName,
    // text, translations, transliterations and definitions (each a map with
    // source and text, its HTML already stripped to plain text).
    QString m_dataPath;
    bool m_hasData = false;
    QVariantList m_surahs;
    int m_selectedSurahId = 1;
    QVariantList m_surahAyahs;
    QVariantList m_ayahs;
    int m_selectedAyahId = 1;
    QStringList m_reciterNames;
    QStringList m_reciterUrls;
    int m_reciterIndex = 0;

    // Playback: the ayah loaded in the player, and whether the surah it
    // belongs to has been played through to its last ayah.
    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audioOutput = nullptr;
    bool m_playing = false;
    int m_currentAyahId = 0;
    bool m_surahFinished = false;
    qint64 m_positionMs = 0;
    qint64 m_durationMs = 0;
    qint64 m_pendingSeekMs = 0;

    // Audio cache: files under m_cacheDir/<reciter id>/<ayah id>.mp3, so a
    // downloaded ayah plays from disk on every later run. Downloads in
    // flight are keyed by their target file path.
    QString m_cacheDir;
    qint64 m_cacheSizeBytes = 0;
    int m_cachedCount = 0;
    bool m_downloading = false;
    int m_repeatMode = 0;
    int m_arabicFontSize = 24;
    bool m_showTransliteration = true;
    int m_transliterationFontSize = 16;
    bool m_showTranslation = true;
    int m_translationFontSize = 16;
    bool m_showDefinitions = true;
    int m_definitionsFontSize = 14;
    bool m_showEnglish = true;
    bool m_showBangla = true;
    QNetworkAccessManager *m_net = nullptr;
    QSettings *m_settings = nullptr;
    QElapsedTimer m_stateClock;
    qint64 m_lastStateSaveMs = -4000;
    bool m_restoring = false;
    int m_pendingSeekAyahId = 0;
    QHash<QString, QNetworkReply *> m_downloads;
    QHash<QString, int> m_downloadAyah;
    QHash<QString, bool> m_pendingAutoplay;

    QUrl sourceUrl(int ayahId) const;
    QString reciterSegment() const;
    QString cachedFilePathFor(int ayahId) const;
    bool isDownloading(int ayahId) const;
    void ensurePlayer();
    void loadAyah(int ayahId, bool autoplay);
    void setSourceNow(int ayahId, const QUrl &url, bool autoplay);
    void startDownload(int ayahId, bool autoplay);
    void onDownloadFinished(QNetworkReply *reply);
    void cancelDownloads();
    void updateDownloading();
    void refreshCacheInfo();
    QList<QFileInfo> cachedFiles() const;
    void switchCacheDir(const QString &dir, bool persist);
    void savePlayerState(bool force);
    void writeNowPlaying();
    void restorePlayerState();
    static QString defaultCacheDir();
    // The ids of the selected surah's ayahs, in order.
    QList<int> surahAyahIds() const;
    int ayahSurah(int ayahId) const;
    void selectSurahInternal(int id);
    void refreshSurahAyahs();
};

// What loadQuranData() reads from the data file.
struct QuranData {
    QVariantList surahs;
    QVariantList ayahs;
    QStringList reciterNames;
    QStringList reciterUrls;
};
