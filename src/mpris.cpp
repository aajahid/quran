#include "mpris.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDebug>

#include "backend.h"

namespace {

const char *objectPath = "/org/mpris/MediaPlayer2";
const char *playerInterface = "org.mpris.MediaPlayer2.Player";

} // namespace

MprisPlayer::MprisPlayer(Backend *backend, QObject *parent)
    : QObject(parent)
    , m_backend(backend)
    , m_bus(QDBusConnection::sessionBus()) {
    if (!m_bus.isConnected()) {
        qWarning() << "No session bus: the media player interface is unavailable.";
        return;
    }
    if (!m_bus.registerService(QStringLiteral("org.mpris.MediaPlayer2.quran"))) {
        qWarning() << "Another Quran player already owns the media player name.";
        return;
    }
    auto *root = new MprisRootAdaptor(this);
    new MprisPlayerAdaptor(this);
    connect(root, &MprisRootAdaptor::raiseRequested, this, &MprisPlayer::raiseRequested);
    connect(root, &MprisRootAdaptor::quitRequested, this, &MprisPlayer::quitRequested);
    m_registered = m_bus.registerObject(QLatin1String(objectPath), this, QDBusConnection::ExportAdaptors);
    if (!m_registered)
        qWarning() << "Registering the media player object failed.";

    // Property changes a client cannot guess: the status flipped, the
    // ayah (and so the title) moved on, or the length became known.
    connect(m_backend, &Backend::playingChanged, this, [this] {
        notifyPlayer({{QStringLiteral("PlaybackStatus"), playbackStatus()}});
    });
    connect(m_backend, &Backend::selectedAyahIdChanged, this, [this] {
        notifyPlayer({
            {QStringLiteral("Metadata"), metadata()},
            {QStringLiteral("Position"), QVariant::fromValue(positionUs())},
            {QStringLiteral("CanGoNext"), canGoNext()},
            {QStringLiteral("CanGoPrevious"), canGoPrevious()},
        });
    });
    connect(m_backend, &Backend::durationMsChanged, this, [this] {
        // Gaining a duration also gains CanPause and CanGoPrevious: until
        // media has loaded they read false, and clients cache them.
        notifyPlayer({
            {QStringLiteral("Metadata"), metadata()},
            {QStringLiteral("CanSeek"), canSeek()},
            {QStringLiteral("CanPause"), hasMedia()},
            {QStringLiteral("CanGoPrevious"), canGoPrevious()},
        });
    });
    connect(m_backend, &Backend::repeatModeChanged, this, [this] {
        notifyPlayer({{QStringLiteral("LoopStatus"), loopStatus()}});
    });
    connect(m_backend, &Backend::reciterIndexChanged, this, [this] {
        notifyPlayer({{QStringLiteral("Metadata"), metadata()}});
    });
}

bool MprisPlayer::hasMedia() const {
    return m_backend->durationMs() > 0;
}

QString MprisPlayer::loopStatus() const {
    switch (m_backend->repeatMode()) {
    case 1:
        return QStringLiteral("Playlist");
    case 2:
        return QStringLiteral("Track");
    default:
        return QStringLiteral("None");
    }
}

QString MprisPlayer::playbackStatus() const {
    if (m_backend->playing())
        return QStringLiteral("Playing");
    return hasMedia() ? QStringLiteral("Paused") : QStringLiteral("Stopped");
}

QVariantMap MprisPlayer::metadata() const {
    QVariantMap map;
    const int id = m_backend->selectedAyahId();
    const QVariantList ayahs = m_backend->ayahs();
    QString title;
    if (id >= 1 && id <= ayahs.count()) {
        const QVariantMap ayah = ayahs.at(id - 1).value<QVariantMap>();
        title = QStringLiteral("%1 %2:%3")
                    .arg(ayah.value("suraName").toString(),
                         ayah.value("sura").toString(), ayah.value("aya").toString());
    }
    map.insert(QStringLiteral("mpris:trackid"),
               QVariant::fromValue(QDBusObjectPath(QStringLiteral("/org/mpris/MediaPlayer2/track/%1").arg(id))));
    map.insert(QStringLiteral("xesam:title"), title);
    const QStringList reciters = m_backend->reciterNames();
    if (m_backend->reciterIndex() >= 0 && m_backend->reciterIndex() < reciters.count())
        map.insert(QStringLiteral("xesam:artist"), QStringList{reciters.at(m_backend->reciterIndex())});
    if (m_backend->durationMs() > 0)
        map.insert(QStringLiteral("mpris:length"), QVariant::fromValue(m_backend->durationMs() * 1000));
    return map;
}

qint64 MprisPlayer::positionUs() const {
    return m_backend->positionMs() * 1000;
}

bool MprisPlayer::canGoNext() const {
    const QVariantList ayahs = m_backend->surahAyahs();
    for (qsizetype i = 0; i < ayahs.count(); ++i) {
        if (ayahs.at(i).value<QVariantMap>().value("id").toInt() == m_backend->selectedAyahId())
            return i + 1 < ayahs.count();
    }
    return false;
}

bool MprisPlayer::canGoPrevious() const {
    return hasMedia();
}

bool MprisPlayer::canSeek() const {
    return m_backend->durationMs() > 0;
}

void MprisPlayer::play() {
    m_backend->play();
}

void MprisPlayer::pause() {
    m_backend->pause();
}

void MprisPlayer::playPause() {
    m_backend->togglePlay();
}

void MprisPlayer::stop() {
    m_backend->pause();
    m_backend->seekTo(0);
    notifySeeked();
}

void MprisPlayer::next() {
    m_backend->nextAyah();
}

void MprisPlayer::previous() {
    m_backend->previousAyah();
    notifySeeked();
}

void MprisPlayer::seek(qint64 offsetUs) {
    m_backend->seekBy(offsetUs / 1000);
    notifySeeked();
}

void MprisPlayer::setPositionUs(qint64 positionUs) {
    m_backend->seekTo(positionUs / 1000);
    notifySeeked();
}

void MprisPlayer::notifyPlayer(const QVariantMap &changed) {
    if (!m_registered)
        return;
    QDBusMessage message = QDBusMessage::createSignal(QLatin1String(objectPath),
                                                      QStringLiteral("org.freedesktop.DBus.Properties"),
                                                      QStringLiteral("PropertiesChanged"));
    message.setArguments({QVariant(QString::fromLatin1(playerInterface)), QVariant::fromValue(changed),
                          QVariant::fromValue(QStringList{})});
    m_bus.send(message);
}

void MprisPlayer::notifySeeked() {
    if (!m_registered)
        return;
    QDBusMessage message = QDBusMessage::createSignal(QLatin1String(objectPath),
                                                      QString::fromLatin1(playerInterface),
                                                      QStringLiteral("Seeked"));
    message.setArguments({QVariant::fromValue(positionUs())});
    m_bus.send(message);
}

MprisRootAdaptor::MprisRootAdaptor(MprisPlayer *parent)
    : QDBusAbstractAdaptor(parent) {
}

void MprisRootAdaptor::Raise() {
    emit raiseRequested();
}

void MprisRootAdaptor::Quit() {
    emit quitRequested();
}

MprisPlayerAdaptor::MprisPlayerAdaptor(MprisPlayer *parent)
    : QDBusAbstractAdaptor(parent)
    , m_player(parent) {
}

QString MprisPlayerAdaptor::playbackStatus() const {
    return m_player->playbackStatus();
}

QString MprisPlayerAdaptor::loopStatus() const {
    return m_player->loopStatus();
}

QVariantMap MprisPlayerAdaptor::metadata() const {
    return m_player->metadata();
}

qlonglong MprisPlayerAdaptor::positionUs() const {
    return m_player->positionUs();
}

bool MprisPlayerAdaptor::canGoNext() const {
    return m_player->canGoNext();
}

bool MprisPlayerAdaptor::canGoPrevious() const {
    return m_player->canGoPrevious();
}

bool MprisPlayerAdaptor::canPlay() const {
    return true;
}

bool MprisPlayerAdaptor::canPause() const {
    return m_player->hasMedia();
}

bool MprisPlayerAdaptor::canSeek() const {
    return m_player->canSeek();
}

void MprisPlayerAdaptor::Play() {
    m_player->play();
}

void MprisPlayerAdaptor::Pause() {
    m_player->pause();
}

void MprisPlayerAdaptor::PlayPause() {
    m_player->playPause();
}

void MprisPlayerAdaptor::Stop() {
    m_player->stop();
}

void MprisPlayerAdaptor::Next() {
    m_player->next();
}

void MprisPlayerAdaptor::Previous() {
    m_player->previous();
}

void MprisPlayerAdaptor::Seek(qlonglong offset) {
    m_player->seek(offset);
}

void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath &trackId, qlonglong position) {
    Q_UNUSED(trackId)
    m_player->setPositionUs(position);
}

void MprisPlayerAdaptor::OpenUri(const QString &uri) {
    Q_UNUSED(uri)
}
