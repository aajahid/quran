#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariant>

class QMediaPlayer;
class QAudioOutput;

// The app's state and work: the Quran data (ayahs, reciters), the selected
// ayah, and the playback of the selected ayah from the selected reciter.
// A value QML shows is a property with a NOTIFY signal, never a getter.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hasData READ hasData NOTIFY hasDataChanged)
    Q_PROPERTY(QVariantList ayahs READ ayahs NOTIFY ayahsChanged)
    Q_PROPERTY(int selectedAyahId READ selectedAyahId NOTIFY selectedAyahIdChanged)
    Q_PROPERTY(QStringList reciterNames READ reciterNames NOTIFY reciterNamesChanged)
    Q_PROPERTY(int reciterIndex READ reciterIndex NOTIFY reciterIndexChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)

public:
    // The data file is next to the executable by default.
    explicit Backend(const QString &dataPath = {}, QObject *parent = nullptr);
    ~Backend() override;

    // Reads the data file on a worker thread, so the window opens at once.
    void load();

    bool hasData() const;
    QVariantList ayahs() const;
    int selectedAyahId() const;
    QStringList reciterNames() const;
    int reciterIndex() const;
    bool playing() const;

    Q_INVOKABLE void selectAyah(int id);
    Q_INVOKABLE void setReciter(int index);
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void restart();

signals:
    void hasDataChanged();
    void ayahsChanged();
    void selectedAyahIdChanged();
    void reciterNamesChanged();
    void reciterIndexChanged();
    void playingChanged();

private:
    // Data, in the shape the QML shows: each ayah is a map with id, sura,
    // aya, suraName, text, translations (each a map with source and text),
    // and definitions (each a map with source and text).
    QString m_dataPath;
    bool m_hasData = false;
    QVariantList m_ayahs;
    int m_selectedAyahId = 1;
    QStringList m_reciterNames;
    QStringList m_reciterUrls;
    int m_reciterIndex = 0;

    // Playback of the selected ayah from the selected reciter.
    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audioOutput = nullptr;
    bool m_playing = false;

    QUrl sourceUrl() const;
    void ensurePlayer();
};

// What loadQuranData() reads from the data file.
struct QuranData {
    QVariantList ayahs;
    QStringList reciterNames;
    QStringList reciterUrls;
};
