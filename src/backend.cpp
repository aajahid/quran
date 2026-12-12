#include "backend.h"

#include <QDebug>
#include <functional>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDirIterator>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>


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
    m_settings = new QSettings(QStringLiteral("aaj"), QStringLiteral("quran"), this);
    const QString saved = m_settings->value(QStringLiteral("cacheDir")).toString();
    m_arabicFontSize = qMax(14, qMin(56, m_settings->value(QStringLiteral("arabicFontSize"), 24).toInt()));
    m_showTransliteration = m_settings->value(QStringLiteral("showTransliteration"), true).toBool();
    m_transliterationFontSize = qMax(10, qMin(40, m_settings->value(QStringLiteral("transliterationFontSize"), 16).toInt()));
    m_showTranslation = m_settings->value(QStringLiteral("showTranslation"), true).toBool();
    m_translationFontSize = qMax(10, qMin(40, m_settings->value(QStringLiteral("translationFontSize"), 16).toInt()));
    m_showDefinitions = m_settings->value(QStringLiteral("showDefinitions"), true).toBool();
    m_definitionsFontSize = qMax(10, qMin(40, m_settings->value(QStringLiteral("definitionsFontSize"), 14).toInt()));
    m_showEnglish = m_settings->value(QStringLiteral("showEnglish"), true).toBool();
    m_showBangla = m_settings->value(QStringLiteral("showBangla"), true).toBool();
    m_cacheDir = QDir::cleanPath(saved.isEmpty() ? defaultCacheDir() : saved);
    m_net = new QNetworkAccessManager(this);
    m_stateClock.start();
    // Last player state (ayah, position, reciter, repeat) is kept in
    // settings: immediately on track or mode changes and pauses,
    // throttled to every two seconds while the position advances.
    connect(this, &Backend::selectedAyahIdChanged, this, [this] { savePlayerState(true); });
    connect(this, &Backend::selectedAyahIdChanged, this, [this] { writeNowPlaying(); });
    connect(this, &Backend::reciterIndexChanged, this, [this] { savePlayerState(true); });
    connect(this, &Backend::repeatModeChanged, this, [this] { savePlayerState(true); });
    connect(this, &Backend::positionMsChanged, this, [this] { savePlayerState(false); });
    connect(this, &Backend::playingChanged, this, [this] {
        if (!m_playing)
            savePlayerState(true);
    });
    if (QCoreApplication::instance()) {
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, [this] {
            savePlayerState(true);
        });
    }
    refreshCacheInfo();
}

void Backend::savePlayerState(bool force) {
    if (m_restoring || !m_settings)
        return;
    const qint64 now = m_stateClock.elapsed();
    if (!force && now - m_lastStateSaveMs < 2000)
        return;
    m_lastStateSaveMs = now;
    m_settings->setValue(QStringLiteral("lastAyahId"), m_selectedAyahId);
    m_settings->setValue(QStringLiteral("lastPositionMs"),
                         m_currentAyahId == m_selectedAyahId ? m_positionMs : 0);
    m_settings->setValue(QStringLiteral("reciterIndex"), m_reciterIndex);
    m_settings->setValue(QStringLiteral("repeatMode"), m_repeatMode);
    m_settings->sync();
}

void Backend::restorePlayerState() {
    if (!m_hasData || !m_settings)
        return;
    const int ayahId = m_settings->value(QStringLiteral("lastAyahId")).toInt();
    const qint64 pos = m_settings->value(QStringLiteral("lastPositionMs")).toLongLong();
    const int reciter = m_settings->value(QStringLiteral("reciterIndex")).toInt();
    const int repeat = m_settings->value(QStringLiteral("repeatMode")).toInt();
    m_restoring = true;
    if (reciter >= 0 && reciter < m_reciterNames.count())
        m_reciterIndex = reciter;
    if (repeat >= 0 && repeat <= 3)
        m_repeatMode = repeat;
    if (ayahId >= 1 && ayahId <= m_ayahs.count()) {
        const int sura = ayahSurah(ayahId);
        if (sura > 0 && sura != m_selectedSurahId) {
            m_selectedSurahId = sura;
            refreshSurahAyahs();
        }
        m_selectedAyahId = ayahId;
        if (pos > 0) {
            m_pendingSeekMs = pos;
            m_pendingSeekAyahId = ayahId;
            loadAyah(ayahId, false);
        }
    }
    m_restoring = false;
}

QString Backend::defaultCacheDir() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath() + QStringLiteral("/quran");
    return QDir::cleanPath(dir);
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
    restorePlayerState();
    emit hasDataChanged();
    emit surahsChanged();
    emit ayahsChanged();
    emit surahAyahsChanged();
    emit selectedSurahIdChanged();
    emit selectedAyahIdChanged();
    emit reciterNamesChanged();
    emit reciterIndexChanged();
    emit repeatModeChanged();
    writeNowPlaying();
}

void Backend::writeNowPlaying() {
    if (!m_hasData || m_selectedAyahId < 1 || m_selectedAyahId > m_ayahs.count())
        return;
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath();
    const QString path = QDir(dir).filePath(QStringLiteral("quran-now-playing.json"));
    const QVariantMap ayah = m_ayahs.at(m_selectedAyahId - 1).value<QVariantMap>();
    QJsonObject object;
    object.insert(QStringLiteral("id"), ayah.value(QStringLiteral("id")).toInt());
    object.insert(QStringLiteral("sura"), ayah.value(QStringLiteral("sura")).toInt());
    object.insert(QStringLiteral("aya"), ayah.value(QStringLiteral("aya")).toInt());
    object.insert(QStringLiteral("text"), ayah.value(QStringLiteral("text")).toString());
    const QByteArray bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    const QString tmpPath = path + QStringLiteral(".tmp");
    QFile tmp(tmpPath);
    if (!tmp.open(QIODevice::WriteOnly))
        return;
    tmp.write(bytes);
    tmp.close();
    QFile::remove(path);
    QFile::rename(tmpPath, path);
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

QString Backend::cacheDir() const { return m_cacheDir; }

qint64 Backend::cacheSizeBytes() const { return m_cacheSizeBytes; }

int Backend::cachedCount() const { return m_cachedCount; }

bool Backend::downloading() const { return m_downloading; }

int Backend::arabicFontSize() const { return m_arabicFontSize; }

bool Backend::showTransliteration() const { return m_showTransliteration; }

int Backend::transliterationFontSize() const { return m_transliterationFontSize; }

bool Backend::showTranslation() const { return m_showTranslation; }

int Backend::translationFontSize() const { return m_translationFontSize; }

bool Backend::showDefinitions() const { return m_showDefinitions; }

int Backend::definitionsFontSize() const { return m_definitionsFontSize; }

bool Backend::showEnglish() const { return m_showEnglish; }

bool Backend::showBangla() const { return m_showBangla; }

void Backend::setArabicFontSize(int size) {
    const int clamped = qMax(14, qMin(56, size));
    if (m_arabicFontSize == clamped)
        return;
    m_arabicFontSize = clamped;
    if (m_settings)
        m_settings->setValue(QStringLiteral("arabicFontSize"), clamped);
    emit arabicFontSizeChanged();
}

void Backend::setShowTransliteration(bool show) {
    if (m_showTransliteration == show)
        return;
    m_showTransliteration = show;
    if (m_settings)
        m_settings->setValue(QStringLiteral("showTransliteration"), show);
    emit showTransliterationChanged();
}

void Backend::setTransliterationFontSize(int size) {
    const int clamped = qMax(10, qMin(40, size));
    if (m_transliterationFontSize == clamped)
        return;
    m_transliterationFontSize = clamped;
    if (m_settings)
        m_settings->setValue(QStringLiteral("transliterationFontSize"), clamped);
    emit transliterationFontSizeChanged();
}

void Backend::setShowTranslation(bool show) {
    if (m_showTranslation == show)
        return;
    m_showTranslation = show;
    if (m_settings)
        m_settings->setValue(QStringLiteral("showTranslation"), show);
    emit showTranslationChanged();
}

void Backend::setTranslationFontSize(int size) {
    const int clamped = qMax(10, qMin(40, size));
    if (m_translationFontSize == clamped)
        return;
    m_translationFontSize = clamped;
    if (m_settings)
        m_settings->setValue(QStringLiteral("translationFontSize"), clamped);
    emit translationFontSizeChanged();
}

void Backend::setShowDefinitions(bool show) {
    if (m_showDefinitions == show)
        return;
    m_showDefinitions = show;
    if (m_settings)
        m_settings->setValue(QStringLiteral("showDefinitions"), show);
    emit showDefinitionsChanged();
}

void Backend::setDefinitionsFontSize(int size) {
    const int clamped = qMax(10, qMin(40, size));
    if (m_definitionsFontSize == clamped)
        return;
    m_definitionsFontSize = clamped;
    if (m_settings)
        m_settings->setValue(QStringLiteral("definitionsFontSize"), clamped);
    emit definitionsFontSizeChanged();
}

void Backend::setShowEnglish(bool show) {
    if (m_showEnglish == show)
        return;
    m_showEnglish = show;
    if (m_settings)
        m_settings->setValue(QStringLiteral("showEnglish"), show);
    emit showEnglishChanged();
}

void Backend::setShowBangla(bool show) {
    if (m_showBangla == show)
        return;
    m_showBangla = show;
    if (m_settings)
        m_settings->setValue(QStringLiteral("showBangla"), show);
    emit showBanglaChanged();
}

int Backend::repeatMode() const { return m_repeatMode; }

void Backend::setRepeatMode(int mode) {
    if (mode < 0 || mode > 3 || m_repeatMode == mode)
        return;
    m_repeatMode = mode;
    if (mode != 0)
        m_surahFinished = false;
    emit repeatModeChanged();
}

void Backend::cycleRepeatMode() {
    setRepeatMode((m_repeatMode + 1) % 4);
}

QString Backend::cachedFilePath(int ayahId) const {
    return cachedFilePathFor(ayahId);
}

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
    // While the selected ayah downloads, playing means playing it as
    // soon as the download lands; the not-yet-loaded source must not be
    // mistaken for the loaded ayah.
    if (isDownloading(m_selectedAyahId)) {
        m_pendingAutoplay[cachedFilePathFor(m_selectedAyahId)] = true;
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
    // Pausing while the ayah downloads also cancels its autoplay on
    // arrival; the file still lands in the cache for next time.
    const QString path = cachedFilePathFor(m_selectedAyahId);
    if (m_pendingAutoplay.contains(path))
        m_pendingAutoplay[path] = false;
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
    if (isDownloading(m_selectedAyahId)) {
        m_pendingAutoplay[cachedFilePathFor(m_selectedAyahId)] = true;
        return;
    }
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
    if (at < 0)
        return;
    if (at + 1 >= ids.count()) {
        // Keep-reading mode crosses into the next surah (wrapping).
        if (m_repeatMode != 3 || m_surahs.isEmpty())
            return;
        const bool wasPlaying = m_playing;
        const int nextSura = m_selectedSurahId >= m_surahs.count() ? 1 : m_selectedSurahId + 1;
        selectSurahInternal(nextSura);
        const QList<int> nextIds = surahAyahIds();
        if (!nextIds.isEmpty())
            selectAyah(nextIds.first());
        if (m_player)
            loadAyah(m_selectedAyahId, wasPlaying);
        return;
    }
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
        // Keep-reading mode crosses back into the previous surah.
        if (at == 0 && m_repeatMode == 3 && !m_surahs.isEmpty()) {
            const bool wasPlaying = m_playing;
            const int prevSura = m_selectedSurahId <= 1 ? m_surahs.count() : m_selectedSurahId - 1;
            selectSurahInternal(prevSura);
            const QList<int> prevIds = surahAyahIds();
            if (!prevIds.isEmpty())
                selectAyah(prevIds.last());
            if (m_player)
                loadAyah(m_selectedAyahId, wasPlaying);
            return;
        }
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

QString Backend::reciterSegment() const {
    if (m_reciterUrls.isEmpty())
        return QStringLiteral("reciter%1").arg(m_reciterIndex);
    const int reciter = qMin(m_reciterIndex, m_reciterUrls.count() - 1);
    QString base = m_reciterUrls.at(reciter);
    while (base.endsWith(QLatin1Char('/')))
        base.chop(1);
    QString segment = base.section(QLatin1Char('/'), -1);
    for (QChar &ch : segment) {
        if (!ch.isLetterOrNumber() && ch != QLatin1Char('.') && ch != QLatin1Char('-') && ch != QLatin1Char('_'))
            ch = QLatin1Char('_');
    }
    return segment.isEmpty() ? QStringLiteral("reciter%1").arg(reciter) : segment;
}

QString Backend::cachedFilePathFor(int ayahId) const {
    return QDir(m_cacheDir).filePath(reciterSegment() + QLatin1Char('/') + QString::number(ayahId) + QStringLiteral(".mp3"));
}

bool Backend::isDownloading(int ayahId) const {
    return m_downloads.contains(cachedFilePathFor(ayahId));
}

void Backend::loadAyah(int ayahId, bool autoplay) {
    ensurePlayer();
    if (sourceUrl(ayahId).isEmpty())
        return;
    m_currentAyahId = ayahId;
    updateDownloading();
    const QString path = cachedFilePathFor(ayahId);
    const QFileInfo info(path);
    if (info.exists() && info.size() > 0) {
        setSourceNow(ayahId, QUrl::fromLocalFile(path), autoplay);
        return;
    }
    // Not cached yet: silence until the download lands, then play from
    // the cache file. The download itself persists for every later run.
    m_player->pause();
    startDownload(ayahId, autoplay);
}

void Backend::setSourceNow(int ayahId, const QUrl &url, bool autoplay) {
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

void Backend::startDownload(int ayahId, bool autoplay) {
    const QString path = cachedFilePathFor(ayahId);
    if (m_downloads.contains(path)) {
        m_pendingAutoplay[path] = autoplay;
        updateDownloading();
        return;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QNetworkRequest request(sourceUrl(ayahId));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("quran/0.1"));
    QNetworkReply *reply = m_net->get(request);
    reply->setProperty("cachePath", path);
    reply->setProperty("ayahId", ayahId);
    m_downloads.insert(path, reply);
    m_downloadAyah.insert(path, ayahId);
    m_pendingAutoplay.insert(path, autoplay);
    connect(reply, &QNetworkReply::finished, this, [this, reply] { onDownloadFinished(reply); });
    updateDownloading();
}

void Backend::onDownloadFinished(QNetworkReply *reply) {
    const QString path = reply->property("cachePath").toString();
    const int ayahId = reply->property("ayahId").toInt();
    const bool autoplay = m_pendingAutoplay.take(path);
    m_downloads.remove(path);
    m_downloadAyah.remove(path);
    bool ok = reply->error() == QNetworkReply::NoError
              && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
    const QByteArray bytes = ok ? reply->readAll() : QByteArray();
    reply->deleteLater();
    ok = ok && !bytes.isEmpty();
    if (ok) {
        const QString partPath = path + QStringLiteral(".part");
        QFile part(partPath);
        if (part.open(QIODevice::WriteOnly) && part.write(bytes) == bytes.size()) {
            part.close();
            QFile::remove(path);
            ok = QFile::rename(partPath, path);
        } else {
            ok = false;
            QFile::remove(partPath);
        }
        if (ok)
            refreshCacheInfo();
        else
            qWarning() << "Caching the downloaded ayah failed:" << path;
    } else {
        qWarning() << "Downloading ayah" << ayahId << "failed; streaming it instead.";
    }
    updateDownloading();
    if (ayahId == m_currentAyahId) {
        if (ok)
            setSourceNow(ayahId, QUrl::fromLocalFile(path), autoplay);
        else
            setSourceNow(ayahId, sourceUrl(ayahId), autoplay);
    }
}

void Backend::cancelDownloads() {
    for (auto it = m_downloads.begin(); it != m_downloads.end(); ++it) {
        it.value()->disconnect();
        it.value()->abort();
        it.value()->deleteLater();
    }
    m_downloads.clear();
    m_downloadAyah.clear();
    m_pendingAutoplay.clear();
    updateDownloading();
}

void Backend::updateDownloading() {
    const bool now = m_currentAyahId > 0 && m_downloadAyah.values().contains(m_currentAyahId);
    if (m_downloading != now) {
        m_downloading = now;
        emit downloadingChanged();
    }
}

void Backend::refreshCacheInfo() {
    // Manual walk with entry-list snapshots: QDirIterator over the cache
    // proved able to spin on a directory here, and a snapshot list is
    // also what clearCache needs before it deletes anything.
    qint64 size = 0;
    int count = 0;
    const QList<QFileInfo> files = cachedFiles();
    for (const QFileInfo &info : files) {
        size += info.size();
        ++count;
    }
    if (size != m_cacheSizeBytes || count != m_cachedCount) {
        m_cacheSizeBytes = size;
        m_cachedCount = count;
        emit cacheInfoChanged();
    }
}

QList<QFileInfo> Backend::cachedFiles() const {
    QList<QFileInfo> files;
    if (!QDir(m_cacheDir).exists())
        return files;
    QList<QString> pending{m_cacheDir};
    while (!pending.isEmpty()) {
        const QString dirPath = pending.takeLast();
        const QDir dir(dirPath);
        for (const QFileInfo &info : dir.entryInfoList({QStringLiteral("*.mp3"), QStringLiteral("*.part")}, QDir::Files))
            files << info;
        for (const QFileInfo &info : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
            pending << info.filePath();
    }
    return files;
}

void Backend::switchCacheDir(const QString &dir, bool persist) {
    if (dir == m_cacheDir)
        return;
    const bool wasPlaying = m_playing;
    const qint64 pos = m_positionMs;
    const int current = m_currentAyahId;
    cancelDownloads();
    m_cacheDir = dir;
    QDir().mkpath(m_cacheDir);
    if (persist)
        m_settings->setValue(QStringLiteral("cacheDir"), m_cacheDir);
    else
        m_settings->remove(QStringLiteral("cacheDir"));
    emit cacheDirChanged();
    refreshCacheInfo();
    if (current > 0 && m_player) {
        m_pendingSeekMs = wasPlaying ? pos : 0;
        m_pendingSeekAyahId = current;
        loadAyah(current, wasPlaying);
    }
}

void Backend::setCacheDir(const QString &path) {
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty()) {
        resetCacheDir();
        return;
    }
    switchCacheDir(QDir::cleanPath(trimmed), true);
}

void Backend::resetCacheDir() {
    switchCacheDir(defaultCacheDir(), false);
}

void Backend::openCacheDir() {
    QDir().mkpath(m_cacheDir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_cacheDir));
}

void Backend::clearCache() {
    cancelDownloads();
    for (const QFileInfo &info : cachedFiles())
        QFile::remove(info.filePath());
    refreshCacheInfo();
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
        if (duration > 0 && m_pendingSeekMs > 0) {
            const qint64 seek = m_pendingSeekMs;
            const bool forCurrent = m_currentAyahId == m_pendingSeekAyahId;
            m_pendingSeekMs = 0;
            m_pendingSeekAyahId = 0;
            if (forCurrent)
                seekTo(seek);
        }
    });
    // A whole surah plays through: at the end of an ayah the next one in
    // the surah starts, and after the last ayah playback stops.
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](const QMediaPlayer::MediaStatus &status) {
        if (status != QMediaPlayer::MediaStatus::EndOfMedia || m_surahFinished)
            return;
        const QList<int> ids = surahAyahIds();
        const int at = ids.indexOf(m_currentAyahId);
        if (m_repeatMode == 2) {
            // Repeat the ayah: it starts again at once.
            loadAyah(m_currentAyahId, true);
        } else if (at >= 0 && at + 1 < ids.count()) {
            const int next = ids.at(at + 1);
            m_selectedAyahId = next;
            emit selectedAyahIdChanged();
            loadAyah(next, true);
        } else if (m_repeatMode == 1 && !ids.isEmpty()) {
            // Repeat the surah: back to its first ayah.
            const int first = ids.first();
            m_selectedAyahId = first;
            emit selectedAyahIdChanged();
            loadAyah(first, true);
        } else if (m_repeatMode == 3) {
            // Keep reading: on into the next surah, wrapping at the end.
            const int nextSura = m_selectedSurahId >= m_surahs.count() ? 1 : m_selectedSurahId + 1;
            selectSurahInternal(nextSura);
            const QList<int> nextIds = surahAyahIds();
            if (!nextIds.isEmpty()) {
                m_selectedAyahId = nextIds.first();
                emit selectedAyahIdChanged();
                loadAyah(nextIds.first(), true);
            }
        } else {
            m_surahFinished = true;
            if (m_playing) {
                m_playing = false;
                emit playingChanged();
            }
        }
    });
}
