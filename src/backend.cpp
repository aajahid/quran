#include "backend.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QCoreApplication>
#include <QRegularExpression>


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

// Tafsir and translation texts arrive with HTML markup; QML shows plain
// text, so the tags go and entities become their characters.
QString plainText(const QString &html) {
    QString text = html;
    text.replace(QLatin1String("<br"), QLatin1String("\n<br"));
    text.replace(QRegularExpression(QStringLiteral("<[^>]*>")), QStringLiteral(" "));
    text.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    text.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    text.replace(QStringLiteral("&apos;"), QStringLiteral("'"));
    text.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    text.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    text.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    text.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    const QRegularExpression numeric(QStringLiteral("&(#[xX][0-9a-fA-F]+|#[0-9]+);"));
    QRegularExpressionMatchIterator it = numeric.globalMatch(text);
    // Rebuild from the matches so offsets stay valid while replacing.
    QString result;
    qsizetype at = 0;
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        result += text.mid(at, match.capturedStart() - at);
        bool ok = false;
        const QString code = match.captured(1).mid(1);
        const uint unit = code.startsWith(QLatin1Char('x')) || code.startsWith(QLatin1Char('X'))
                              ? code.mid(1).toUInt(&ok, 16)
                              : code.toUInt(&ok, 10);
        result += ok ? QChar(static_cast<char16_t>(unit)) : match.captured();
        at = match.capturedEnd();
    }
    result += text.mid(at);
    result.replace(QRegularExpression(QStringLiteral("[ \t]+")), QStringLiteral(" "));
    result.replace(QRegularExpression(QStringLiteral(" ?\n ?")), QStringLiteral("\n"));
    return result.trimmed();
}

void stripHtml(QVariantList &entries) {
    for (QVariant &entry : entries) {
        QVariantMap map = entry.toMap();
        if (map.contains("text"))
            map["text"] = plainText(map.value("text").toString());
        entry = QVariant::fromValue(map);
    }
}

// Reads the data file and shapes it: each surah as a map (id, name, nameAr,
// ayahCount), each ayah as a map (id, sura, aya, suraName, text,
// translations, transliterations, definitions), each reciter as a name and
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
    QHash<int, int> ayahCounts;
    if (root.contains("surahs")) {
        for (const QJsonValue &surah : root["surahs"].toArray()) {
            const int id = surah["id"].toInt();
            surahNames.insert(id, surah["name"].toString());
            QVariantMap map = jsonValueToVariant(surah).toMap();
            map["ayahCount"] = 0;
            data.surahs << QVariant::fromValue(map);
        }
    }

    if (root.contains("ayahs")) {
        for (const QJsonValue &ayah : root["ayahs"].toArray()) {
            QVariantMap map = jsonValueToVariant(ayah).toMap();
            const int sura = map.value("sura").toInt();
            map["suraName"] = surahNames.value(sura, QString());
            // Ornate end-of-ayah marks and brackets have no glyph in most
            // fonts and read as stray characters after the text.
            QString text = map.value("text").toString();
            QString cleaned;
            for (const QChar ch : text) {
                const ushort unit = ch.unicode();
                if ((unit >= 0xF000 && unit <= 0xF0FF) || (unit >= 0xFC00 && unit <= 0xFC0F)
                    || unit == 0x06DD || unit == 0x06DE || unit == 0x06E9 || unit == 0x06FD
                    || unit == 0x06FE || unit == 0xFD3E || unit == 0xFD3F)
                    continue;
                cleaned += ch;
            }
            map["text"] = cleaned.simplified();
            ayahCounts[sura]++;
            for (const QString &key : {QStringLiteral("translations"), QStringLiteral("transliterations"),
                                       QStringLiteral("definitions")}) {
                QVariantList entries = map.value(key).toList();
                stripHtml(entries);
                map[key] = entries;
            }
            data.ayahs << QVariant::fromValue(map);
        }
    }
    for (QVariant &surah : data.surahs) {
        QVariantMap map = surah.toMap();
        map["ayahCount"] = ayahCounts.value(map.value("id").toInt());
        surah = QVariant::fromValue(map);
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
    m_surahs = data.surahs;
    m_ayahs = data.ayahs;
    m_reciterNames = data.reciterNames;
    m_reciterUrls = data.reciterUrls;
    m_hasData = true;
    refreshSurahAyahs();
    emit hasDataChanged();
    emit surahsChanged();
    emit ayahsChanged();
    emit surahAyahsChanged();
    emit reciterNamesChanged();
}

bool Backend::hasData() const { return m_hasData; }

QVariantList Backend::surahs() const { return m_surahs; }

int Backend::selectedSurahId() const { return m_selectedSurahId; }

QVariantList Backend::surahAyahs() const { return m_surahAyahs; }

QVariantList Backend::ayahs() const { return m_ayahs; }

int Backend::selectedAyahId() const { return m_selectedAyahId; }

QStringList Backend::reciterNames() const { return m_reciterNames; }

int Backend::reciterIndex() const { return m_reciterIndex; }

bool Backend::playing() const { return m_playing; }

qint64 Backend::positionMs() const { return m_positionMs; }

qint64 Backend::durationMs() const { return m_durationMs; }

int Backend::ayahSurah(int ayahId) const {
    if (ayahId < 1 || ayahId > m_ayahs.count())
        return 0;
    return m_ayahs.at(ayahId - 1).value<QVariantMap>().value("sura").toInt();
}

QList<int> Backend::surahAyahIds() const {
    QList<int> ids;
    for (const QVariant &ayah : m_surahAyahs)
        ids << ayah.value<QVariantMap>().value("id").toInt();
    return ids;
}

void Backend::refreshSurahAyahs() {
    m_surahAyahs.clear();
    for (const QVariant &ayah : m_ayahs) {
        if (ayah.value<QVariantMap>().value("sura").toInt() == m_selectedSurahId)
            m_surahAyahs << ayah;
    }
}

void Backend::selectSurahInternal(int id) {
    if (id < 1 || id > m_surahs.count() || m_selectedSurahId == id)
        return;
    m_selectedSurahId = id;
    emit selectedSurahIdChanged();
    refreshSurahAyahs();
    emit surahAyahsChanged();
}

void Backend::selectSurah(int id) {
    if (!m_hasData || id < 1 || id > m_surahs.count() || m_selectedSurahId == id)
        return;
    // Switching surah stops whatever was playing; the new surah's first
    // ayah becomes the selected one, loaded paused.
    if (m_playing)
        pause();
    m_surahFinished = false;
    selectSurahInternal(id);
    const QList<int> ids = surahAyahIds();
    if (!ids.isEmpty()) {
        m_selectedAyahId = ids.first();
        emit selectedAyahIdChanged();
        if (m_player)
            loadAyah(m_selectedAyahId, false);
    }
}

void Backend::selectAyah(int id) {
    if (id < 1 || id > m_ayahs.count())
        return;
    if (m_selectedAyahId == id)
        return;
    const int sura = ayahSurah(id);
    if (sura > 0 && sura != m_selectedSurahId)
        selectSurahInternal(sura);
    m_selectedAyahId = id;
    emit selectedAyahIdChanged();
    // While the surah plays, following another ayah hears that ayah; while
    // paused, it is loaded so the seek bar shows its length.
    if (m_playing)
        loadAyah(id, true);
    else if (m_player)
        loadAyah(id, false);
}

void Backend::setReciter(int index) {
    if (index < 0 || index >= m_reciterNames.count())
        return;
    if (m_reciterIndex == index)
        return;
    m_reciterIndex = index;
    emit reciterIndexChanged();
    if (m_playing)
        loadAyah(m_selectedAyahId, true);
}

void Backend::play() {
    if (!m_hasData)
        return;
    ensurePlayer();
    // A surah played through to its end starts again from its first ayah.
    if (m_surahFinished) {
        playSurah();
        return;
    }
    // Resume in place when the selected ayah is still loaded; only a
    // different ayah, or a finished one, loads from its start.
    const bool loaded = m_currentAyahId == m_selectedAyahId && m_player->source().isValid()
                        && m_player->mediaStatus() != QMediaPlayer::EndOfMedia
                        && m_player->mediaStatus() != QMediaPlayer::InvalidMedia;
    if (loaded) {
        m_player->play();
    } else {
        loadAyah(m_selectedAyahId, true);
    }
}

void Backend::playSurah() {
    if (!m_hasData)
        return;
    ensurePlayer();
    const QList<int> ids = surahAyahIds();
    if (ids.isEmpty())
        return;
    selectAyah(ids.first());
    m_surahFinished = false;
    loadAyah(m_selectedAyahId, true);
}

void Backend::playFromAyah(int id) {
    if (!m_hasData || id < 1 || id > m_ayahs.count())
        return;
    ensurePlayer();
    selectAyah(id);
    m_surahFinished = false;
    loadAyah(m_selectedAyahId, true);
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
    m_surahFinished = false;
    if (m_currentAyahId != m_selectedAyahId) {
        loadAyah(m_selectedAyahId, true);
        return;
    }
    m_player->setPosition(0);
    m_player->play();
}

void Backend::seekTo(qint64 positionMs) {
    if (!m_player || m_durationMs <= 0)
        return;
    const qint64 target = qMax<qint64>(0, qMin(positionMs, m_durationMs));
    m_player->setPosition(target);
    if (target < m_durationMs)
        m_surahFinished = false;
    if (m_positionMs != target) {
        m_positionMs = target;
        emit positionMsChanged();
    }
}

void Backend::seekBy(qint64 deltaMs) {
    seekTo(m_positionMs + deltaMs);
}

void Backend::nextAyah() {
    const QList<int> ids = surahAyahIds();
    const int at = ids.indexOf(m_currentAyahId > 0 ? m_currentAyahId : m_selectedAyahId);
    if (at < 0 || at + 1 >= ids.count())
        return;
    const bool wasPlaying = m_playing;
    selectAyah(ids.at(at + 1));
    if (m_player)
        loadAyah(m_selectedAyahId, wasPlaying);
}

void Backend::previousAyah() {
    // Well into an ayah, "previous" restarts it, as in every audio player.
    if (m_positionMs > 3000) {
        seekTo(0);
        return;
    }
    const QList<int> ids = surahAyahIds();
    const int at = ids.indexOf(m_currentAyahId > 0 ? m_currentAyahId : m_selectedAyahId);
    if (at <= 0) {
        seekTo(0);
        return;
    }
    const bool wasPlaying = m_playing;
    selectAyah(ids.at(at - 1));
    if (m_player)
        loadAyah(m_selectedAyahId, wasPlaying);
}

QUrl Backend::sourceUrl(int ayahId) const {
    if (!m_hasData || ayahId < 1 || ayahId > m_ayahs.count())
        return QUrl();
    if (m_reciterUrls.isEmpty())
        return QUrl();
    const int reciter = qMin(m_reciterIndex, m_reciterUrls.count() - 1);
    return QUrl(m_reciterUrls.at(reciter) + QString::number(ayahId) + ".mp3");
}

void Backend::loadAyah(int ayahId, bool autoplay) {
    ensurePlayer();
    const QUrl url = sourceUrl(ayahId);
    if (url.isEmpty())
        return;
    m_currentAyahId = ayahId;
    m_surahFinished = false;
    m_positionMs = 0;
    emit positionMsChanged();
    m_durationMs = 0;
    emit durationMsChanged();
    m_player->setSource(url);
    if (autoplay)
        m_player->play();
    else
        m_player->pause();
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
    connect(m_player, &QMediaPlayer::positionChanged, this, [this](qint64 position) {
        if (m_positionMs != position) {
            m_positionMs = position;
            emit positionMsChanged();
        }
    });
    connect(m_player, &QMediaPlayer::durationChanged, this, [this](qint64 duration) {
        if (m_durationMs != duration) {
            m_durationMs = duration;
            emit durationMsChanged();
        }
    });
    // A whole surah plays through: at the end of an ayah the next one in
    // the surah starts, and after the last ayah playback stops.
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](const QMediaPlayer::MediaStatus &status) {
        if (status != QMediaPlayer::MediaStatus::EndOfMedia || m_surahFinished)
            return;
        const QList<int> ids = surahAyahIds();
        const int at = ids.indexOf(m_currentAyahId);
        if (at >= 0 && at + 1 < ids.count()) {
            const int next = ids.at(at + 1);
            m_selectedAyahId = next;
            emit selectedAyahIdChanged();
            loadAyah(next, true);
        } else {
            m_surahFinished = true;
            if (m_playing) {
                m_playing = false;
                emit playingChanged();
            }
        }
    });
}
