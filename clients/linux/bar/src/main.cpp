#include "desktop.h"
#include "session.h"

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QStandardPaths>

int main(int argc, char **argv) {
    QGuiApplication::setDesktopFileName("freefall");
    QGuiApplication app(argc, argv);
    app.setApplicationName("freefall-bar");
    app.setApplicationVersion("0.1.1");
    QQuickStyle::setStyle("Material");

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"quit", "Close this user's floating bar."});
    parser.addOption({"demo", "Run the built-in offline demo on a simulated screen."});
    parser.process(app);

    const auto socket = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/freefall-bar";
    QLockFile lock(socket + ".lock");
    if (!lock.tryLock()) {
        QLocalSocket peer;
        peer.connectToServer(socket);
        if (!peer.waitForConnected(800))
            return 1;
        const QByteArray command = parser.isSet("quit") ? "quit\n"
            : parser.isSet("demo") ? "demo\n" : "show\n";
        peer.write(command);
        peer.waitForBytesWritten(500);
        return 0;
    }
    if (parser.isSet("quit"))
        return 0;
    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(socket);
    if (!server.listen(socket))
        return 1;

    auto image = QDir::homePath() + "/.local/bin/freefall";
    if (!QFileInfo::exists(image))
        image = QStandardPaths::findExecutable("freefall");
    Desktop desktop;
    // Only offer the Hyprland-specific repair in a Hyprland session.
    const QString systemctl = "/usr/bin/systemctl";
    const bool hyprland = !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")
        && QGuiApplication::platformName().startsWith("wayland");
    const auto client = QCoreApplication::applicationDirPath() + "/freefall-bar-client";
    Session session(image, client, hyprland && QFileInfo(systemctl).isExecutable() ? systemctl : QString());
    QQmlApplicationEngine engine;
    QObject::connect(&desktop, &Desktop::styleChanged, &engine, &QQmlEngine::retranslate);
    engine.setInitialProperties({{"desktop", QVariant::fromValue(&desktop)},
                                 {"session", QVariant::fromValue(&session)}});
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *view = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    desktop.attach(view);
    QObject::connect(&server, &QLocalServer::newConnection, &desktop, [&] {
        while (auto *peer = server.nextPendingConnection()) {
            QObject::connect(peer, &QLocalSocket::disconnected, peer, &QObject::deleteLater);
            QObject::connect(peer, &QLocalSocket::readyRead, &desktop, [&, peer] {
                if (!peer->canReadLine())
                    return;
                const auto command = peer->readLine(16);
                if (command == "quit\n") {
                    app.quit();
                } else {
                    desktop.showBar();
                    if (command == "demo\n" && session.phase() == Session::Idle)
                        session.runDemo();
                }
                peer->disconnectFromServer();
            });
        }
    });
    view->show();
    if (parser.isSet("demo"))
        session.runDemo();
    return app.exec();
}
