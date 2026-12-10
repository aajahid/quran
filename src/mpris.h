#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QObject>
#include <QVariantMap>

class Backend;

// The MPRIS player interface (org.mpris.MediaPlayer2.quran) over the
// backend's playback: Play, Pause, Next, Previous and Seek for the bar
// widget and media keys, and Raise to bring the window back.
class MprisPlayer : public QObject {
    Q_OBJECT

public:
    explicit MprisPlayer(Backend *backend, QObject *parent = nullptr);

    QString playbackStatus() const;
    QVariantMap metadata() const;
    qint64 positionUs() const;
    bool canGoNext() const;
    bool canGoPrevious() const;
    bool canSeek() const;
    bool hasMedia() const;

    void play();
    void pause();
    void playPause();
    void stop();
    void next();
    void previous();
    void seek(qint64 offsetUs);
    void setPositionUs(qint64 positionUs);

signals:
    void raiseRequested();
    void quitRequested();

private:
    Backend *m_backend;
    QDBusConnection m_bus;
    bool m_registered = false;

    void notifyPlayer(const QVariantMap &changed);
    void notifySeeked();
};

// org.mpris.MediaPlayer2: identity, and Raise and Quit for the window.
class MprisRootAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit)
    Q_PROPERTY(bool CanRaise READ canRaise)
    Q_PROPERTY(bool HasTrackList READ hasTrackList)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes)

public:
    explicit MprisRootAdaptor(MprisPlayer *parent);
    bool canQuit() const { return true; }
    bool canRaise() const { return true; }
    bool hasTrackList() const { return false; }
    QString identity() const { return QStringLiteral("Quran"); }
    QString desktopEntry() const { return QStringLiteral("quran"); }
    QStringList supportedUriSchemes() const { return {}; }
    QStringList supportedMimeTypes() const { return {}; }

public Q_SLOTS:
    Q_SCRIPTABLE void Raise();
    Q_SCRIPTABLE void Quit();

signals:
    void raiseRequested();
    void quitRequested();
};

// org.mpris.MediaPlayer2.Player: the playback itself, ayah by ayah.
class MprisPlayerAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(QString LoopStatus READ loopStatus)
    Q_PROPERTY(bool Shuffle READ shuffle)
    Q_PROPERTY(double Rate READ rate)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(qlonglong Position READ positionUs)
    Q_PROPERTY(double MinimumRate READ minimumRate)
    Q_PROPERTY(double MaximumRate READ maximumRate)
    Q_PROPERTY(bool CanGoNext READ canGoNext)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious)
    Q_PROPERTY(bool CanPlay READ canPlay)
    Q_PROPERTY(bool CanPause READ canPause)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ canControl)

public:
    explicit MprisPlayerAdaptor(MprisPlayer *parent);
    QString playbackStatus() const;
    QString loopStatus() const { return QStringLiteral("None"); }
    bool shuffle() const { return false; }
    double rate() const { return 1.0; }
    QVariantMap metadata() const;
    qlonglong positionUs() const;
    double minimumRate() const { return 1.0; }
    double maximumRate() const { return 1.0; }
    bool canGoNext() const;
    bool canGoPrevious() const;
    bool canPlay() const;
    bool canPause() const;
    bool canSeek() const;
    bool canControl() const { return true; }

public Q_SLOTS:
    Q_SCRIPTABLE void Play();
    Q_SCRIPTABLE void Pause();
    Q_SCRIPTABLE void PlayPause();
    Q_SCRIPTABLE void Stop();
    Q_SCRIPTABLE void Next();
    Q_SCRIPTABLE void Previous();
    Q_SCRIPTABLE void Seek(qlonglong offset);
    Q_SCRIPTABLE void SetPosition(const QDBusObjectPath &trackId, qlonglong position);
    Q_SCRIPTABLE void OpenUri(const QString &uri);

private:
    MprisPlayer *m_player;
};
