#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariant>

class QMediaPlayer;
class QAudioOutput;

// The app's state and work: the Quran data (surahs, ayahs, reciters), the
// selected surah and ayah, and the playback of a whole surah ayah by ayah
// from the selected reciter, with seek within the current ayah.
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

    QUrl sourceUrl(int ayahId) const;
    void ensurePlayer();
    void loadAyah(int ayahId, bool autoplay);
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
