#include "backend.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QCoreApplication>


#include <QMediaPlayer>
#include <QAudioOutput>

namespace {

// A JSON value becomes the shape QML sees: objects as maps, arrays as lists.
QVariant jsonValueToVariant(const QJsonValue &value) {
    if (value.isObject()) {
        const QJsonObject object = value.toObject();
        QVariantMap map;
        for (auto it = object.begin(); it != object.end(); ++it)
            map.insert(it.key(), jsonValueToVariant(it.value()));
        return QVariant::fromValue(map);
    }
    if (value.isArray()) {
        QVariantList list;
        for (const QJsonValue &element : value.toArray())
            list << jsonValueToVariant(element);
        return QVariant::fromValue(list);
    }
    return value.toVariant();
}

// Reads the data file and shapes it: each ayah as a map (id, sura, aya,
// suraName, text, translations, definitions), each reciter as a name and
// its audio base for <ayah id>.mp3 files.
QuranData loadQuranData(const QString &path) {
    QuranData data;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "The Quran data file is missing:" << path;
        return data;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject())
        return data;
    const QJsonObject root = document.object();

    // Surah names by surah number, so each ayah can show its surah's name.
    QHash<int, QString> surahNames;
    if (root.contains("surahs")) {
        for (const QJsonValue &surah : root["surahs"].toArray()) {
            const int id = surah["id"].toInt();
            surahNames.insert(id, surah["name"].toString());
        }
    }

    if (root.contains("ayahs")) {
        for (const QJsonValue &ayah : root["ayahs"].toArray()) {
            QVariantMap map = jsonValueToVariant(ayah).toMap();
            const int sura = map.value("sura").toInt();
            map["suraName"] = surahNames.value(sura, QString());
            data.ayahs << QVariant::fromValue(map);
        }
    }
    if (root.contains("reciters")) {
        for (const QJsonValue &reciter : root["reciters"].toArray()) {
            data.reciterNames << reciter["name"].toString();
            data.reciterUrls << reciter["url"].toString();
        }
    }
    return data;
}

} // namespace

Backend::Backend(const QString &dataPath, QObject *parent)
    : QObject(parent) {
    m_dataPath = dataPath.isEmpty() ? QDir(QCoreApplication::applicationDirPath()).filePath("quran.json") : dataPath;
}

Backend::~Backend() = default;

void Backend::load() {
    if (m_hasData)
        return;
    const QuranData data = loadQuranData(m_dataPath);
    if (data.ayahs.isEmpty() && data.reciterNames.isEmpty())
        return;
    m_ayahs = data.ayahs;
    m_reciterNames = data.reciterNames;
    m_reciterUrls = data.reciterUrls;
    m_hasData = true;
    emit hasDataChanged();
    emit ayahsChanged();
    emit reciterNamesChanged();
}

bool Backend::hasData() const { return m_hasData; }

QVariantList Backend::ayahs() const { return m_ayahs; }

int Backend::selectedAyahId() const { return m_selectedAyahId; }

QStringList Backend::reciterNames() const { return m_reciterNames; }

int Backend::reciterIndex() const { return m_reciterIndex; }

bool Backend::playing() const { return m_playing; }

void Backend::selectAyah(int id) {
    if (id < 1 || id > m_ayahs.count())
        return;
    if (m_selectedAyahId == id)
        return;
    m_selectedAyahId = id;
    emit selectedAyahIdChanged();
    if (m_playing)
        play();
}

void Backend::setReciter(int index) {
    if (index < 0 || index >= m_reciterNames.count())
        return;
    if (m_reciterIndex == index)
        return;
    m_reciterIndex = index;
    emit reciterIndexChanged();
    if (m_playing)
        play();
}

void Backend::play() {
    if (!m_hasData)
        return;
    ensurePlayer();
    const QUrl url = sourceUrl();
    if (url.isEmpty())
        return;
    m_player->setSource(url);
    m_player->play();
}

void Backend::pause() {
    if (m_player)
        m_player->pause();
}

void Backend::togglePlay() {
    if (m_playing)
        pause();
    else
        play();
}

void Backend::restart() {
    if (!m_player) {
        play();
        return;
    }
    m_player->setPosition(0);
    m_player->play();
}

QUrl Backend::sourceUrl() const {
    if (!m_hasData || m_selectedAyahId < 1 || m_selectedAyahId > m_ayahs.count())
        return QUrl();
    if (m_reciterUrls.isEmpty())
        return QUrl();
    const int reciter = qMin(m_reciterIndex, m_reciterUrls.count() - 1);
    return QUrl(m_reciterUrls.at(reciter) + QString::number(m_selectedAyahId) + ".mp3");
}

void Backend::ensurePlayer() {
    if (m_player)
        return;
    m_player = new QMediaPlayer(this);
    m_audioOutput = new QAudioOutput(this);
    m_player->setAudioOutput(m_audioOutput);
    connect(m_player, &QMediaPlayer::playingChanged, this, [this](bool playing) {
        if (m_playing != playing) {
            m_playing = playing;
            emit playingChanged();
        }
    });
    // The chosen repeat: when the ayah's audio ends, it restarts instead of
    // moving on to the next ayah.
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](const QMediaPlayer::MediaStatus &status) {
        if (status == QMediaPlayer::MediaStatus::EndOfMedia) {
            m_player->setPosition(0);
            m_player->play();
        }
    });
}
