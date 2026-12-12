// quran — one line on what it does.

#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "mpris.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName("aaj");
    app.setApplicationName("quran");
    app.setApplicationVersion("0.1.0");

    // Matches the window to quran.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("quran");
    app.setWindowIcon(QIcon::fromTheme("quran", QIcon(":/quran.svg")));

    // One instance at a time: a second launch asks the first to show its
    // window (the bar widget's open button relies on this while the window
    // is minimized to the bar) and exits. The offscreen look mode is exempt
    // so it can always take its screenshot.
    const bool lookMode = !qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT").isEmpty();
    QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeDir.isEmpty())
        runtimeDir = QDir::tempPath();
    QLockFile instanceLock(runtimeDir + "/quran.lock");
    instanceLock.setStaleLockTime(1000);
    if (!lookMode && !instanceLock.tryLock(100)) {
        instanceLock.removeStaleLockFile();
        if (!instanceLock.tryLock(100)) {
            QLocalSocket socket;
            socket.connectToServer(QStringLiteral("quran"));
            if (socket.waitForConnected(1000)) {
                socket.write("show\n");
                socket.waitForBytesWritten(1000);
            }
            return 0;
        }
    }
    QLocalServer localServer;
    if (!localServer.listen(QStringLiteral("quran"))) {
        QLocalServer::removeServer(QStringLiteral("quran"));
        localServer.listen(QStringLiteral("quran"));
    }

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;
    backend.load();

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window)
        return 1;
    auto showWindow = [window] {
        window->show();
        window->raise();
        window->requestActivate();
    };
    // The media player interface: the bar widget and media keys drive
    // playback while the window is hidden, and Raise brings it back.
    MprisPlayer mpris(&backend);
    QObject::connect(&mpris, &MprisPlayer::raiseRequested, &app, showWindow);
    QObject::connect(&mpris, &MprisPlayer::quitRequested, &app, [] { QCoreApplication::quit(); });
    QObject::connect(&localServer, &QLocalServer::newConnection, &app, [&localServer, showWindow] {
        while (localServer.hasPendingConnections()) {
            QLocalSocket *socket = localServer.nextPendingConnection();
            socket->readAll();
            socket->deleteLater();
            showWindow();
        }
    });

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
