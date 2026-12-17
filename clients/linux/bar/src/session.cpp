#include "session.h"

#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <csignal>

namespace {
QString newToken() {
    quint32 words[8];
    QRandomGenerator::system()->fillRange(words);
    return QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(words), sizeof(words)).toHex());
}

// The AppImage runtime, its FUSE helper and the actual program can have
// distinct PIDs. Each launch owns a new session, never the user's terminal.
void stop(QProcess &process) {
    QSignalBlocker block(&process);
    if (process.state() == QProcess::Starting)
        process.waitForStarted(250);
    const auto pid = process.processId();
    if (pid > 1) {
        ::kill(-pid, SIGTERM);
        if (!process.waitForFinished(350)) {
            ::kill(-pid, SIGKILL);
            process.waitForFinished(500);
        }
    }
    process.setProcessEnvironment({});
}

QString errorText(const QByteArray &bytes) {
    const auto lines = QString::fromUtf8(bytes).trimmed().split('\n');
    for (auto it = lines.crbegin(); it != lines.crend(); ++it) {
        if (it->startsWith("error: "))
            return it->mid(7).left(800);
    }
    return lines.last().left(800);
}

QString answerText(const QString &out) {
    QStringList parts;
    bool reading = false;
    int steps = 0;
    for (const auto &line : out.split('\n')) {
        if (line.startsWith("say: ")) {
            parts.append(line.mid(5));
            reading = true;
        } else if (line.startsWith("log: ") || line.startsWith("released: ")) {
            reading = false;
        } else if (reading) {
            parts.append(line);
        } else if (line.startsWith("c_") && line.contains(" ok=true")) {
            ++steps;
        }
    }
    const auto text = parts.join('\n').trimmed();
    if (!text.isEmpty())
        return text;
    if (steps == 1)
        return Session::tr("Completed one step.");
    if (steps)
        return Session::tr("Completed %1 steps.").arg(steps);
    return Session::tr("Freefall finished without a text reply.");
}
}

Session::Session(const QString &appImage, const QString &linuxClient, const QString &portalControl)
    : executable(appImage), clientPath(linuxClient), control(portalControl) {
    for (auto *process : {&brain, &client}) {
        process->setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
        connect(process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                finish(Error, tr("Cannot start Freefall. Check the AppImage and its permissions."));
        });
    }
    connect(&brain, &QProcess::finished, this, [this] {
        auto detail = errorText(brain.readAllStandardError());
        finish(Error, detail.isEmpty() ? tr("Freefall closed unexpectedly.") : detail);
    });
    connect(&client, &QProcess::finished, this, &Session::clientFinished);
    // On Wayland the real client opens the picker before connecting to
    // the brain. Leave stdout intact for the final ownership check.
    connect(&client, &QProcess::readyReadStandardOutput, this, [this] {
        if (waitingForScreen() && client.peek(8).startsWith("session ")) {
            picking = false;
            emit changed();
        }
    });
    restart.setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
    connect(&restart, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(Error, tr("Could not restart screen sharing. Your question is still in the bar."));
    });
    connect(&restart, &QProcess::finished, this, [this](int status, QProcess::ExitStatus how) {
        if (status == 0 && how == QProcess::NormalExit)
            reset();
        else
            finish(Error, tr("Could not restart screen sharing. Your question is still in the bar."));
    });
    deadline.setSingleShot(true);
    connect(&deadline, &QTimer::timeout, this, [this] {
        if (state == Consent)
            reset();
        else
            finish(Error, tr("Freefall timed out. Try again."));
    });
    // 'brain listening' is printed just before bind(). Wait for the actual
    // socket. Only the authenticated client will send a task to this port.
    retry.setInterval(75);
    connect(&retry, &QTimer::timeout, this, [this] {
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, port);
        if (socket.waitForConnected(10)) {
            retry.stop();
            launchClient(!demo);
        }
    });
}

Session::~Session() {
    stop(restart);
    stop(client);
    stop(brain);
}

void Session::update(Phase phase) {
    state = phase;
    emit changed();
}

void Session::finish(Phase phase, const QString &message) {
    deadline.stop();
    retry.stop();
    stop(restart);
    stop(client);
    stop(brain);
    home.reset();
    prompt.clear();
    services.clear();
    reply = message;
    update(phase);
}

void Session::reset() {
    demo = false;
    finish(Idle);
}

void Session::ask(const QString &text, const QString &requestedMode) {
    if ((requestedMode == "guide" || requestedMode == "dry-run") && !text.trimmed().isEmpty())
        start(false, text.trimmed(), requestedMode);
}

void Session::runDemo() {
    start(true, "hi", "dry-run");
}

void Session::start(bool offline, const QString &text, const QString &requestedMode) {
    if (state == Preparing || state == Running || state == Consent || state == RestartingPortal)
        return;
    demo = offline;
    if (!QFileInfo(executable).isExecutable()) {
        finish(Error, tr("Install the Freefall AppImage as ~/.local/bin/freefall first."));
        return;
    }
    if (!QFileInfo(clientPath).isExecutable()) {
        finish(Error, tr("Freefall’s Linux client is missing. Reinstall the bar."));
        return;
    }

    // Both processes share an ephemeral home. In particular --yes must
    // never remember a GUI approval for later terminal sessions.
    home = std::make_unique<QTemporaryDir>();
    QTcpServer reservation;
    if (!home->isValid() || !reservation.listen(QHostAddress::LocalHost)) {
        finish(Error, tr("Cannot create a private Freefall session."));
        return;
    }
    port = reservation.serverPort();
    reservation.close();
    url = QString("ws://127.0.0.1:%1/v1/session").arg(port);
    auto env = QProcessEnvironment::systemEnvironment();
    const auto provider = offline ? QString("fake:demo") : env.value("FREEFALL_PROVIDER", "chatgpt:");
    env.insert("HOME", home->path());
    env.insert("FREEFALL_OWNER_TOKEN", newToken());
    env.insert("FREEFALL_OWNER_BRAIN", url);
    env.insert("FREEFALL_DATA_DIR", home->path() + "/data");
    env.insert("FREEFALL_LOG_SESSIONS", "false");
    env.insert("FREEFALL_RUNS_DIR", home->path() + "/runs");
    env.remove("FREEFALL_BAR_SUMMARY");
    auto clientEnv = env;
    if (!offline && requestedMode == "dry-run")
        clientEnv.insert("FREEFALL_BAR_SUMMARY", "1");
    client.setProcessEnvironment(clientEnv);
    env.insert("FREEFALL_EXIT_WITH_APP", "1");
    // The isolated HOME must not redirect Codex to an unconfigured shim.
    // The provider still checks the selected executable's owner and mode.
    if (!offline) {
        if (!env.contains("CODEX_HOME"))
            env.insert("CODEX_HOME", QDir::homePath() + "/.codex");
        const auto codex = QDir::homePath() + "/.local/bin/codex";
        if (!env.contains("FREEFALL_CODEX_BIN") && QFileInfo(codex).isExecutable())
            env.insert("FREEFALL_CODEX_BIN", codex);
    }
    brain.setProcessEnvironment(env);
    brain.setWorkingDirectory(home->path());
    client.setWorkingDirectory(home->path());
    prompt = text;
    mode = requestedMode;
    reply.clear();
    services.clear();
    update(Preparing);
    deadline.start(15000);
    retry.start();
    brain.start(executable, {"brain", "--port", QString::number(port), "--provider", provider,
                             "--decider", "local", "--stt", "off", "--pointer", "off",
                             "--only-named-hosted"});
}

void Session::launchClient(bool probe) {
    QStringList args{"--brain", url};
    if (!probe) {
        args << (demo ? "--fake" : "--yes") << "--mode" << mode << "--seconds" << "90" << "--text" << prompt;
        picking = !demo && (!qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")
                            || qEnvironmentVariable("XDG_SESSION_TYPE") == "wayland");
        deadline.start(240000);
        update(Running);
    }
    client.start(clientPath, args);
}

void Session::allowOnce() {
    if (state == Consent)
        launchClient(false);
}

void Session::restartPortal() {
    if (!canRestartPortal())
        return;
    // The user confirms this separately. Restart only the user service,
    // then return to the editor without submitting or approving anything.
    update(RestartingPortal);
    deadline.start(15000);
    restart.setProcessEnvironment(QProcessEnvironment::systemEnvironment());
    restart.start(control, {"--user", "restart", "xdg-desktop-portal-hyprland.service"});
}

void Session::clientFinished(int status, QProcess::ExitStatus how) {
    const auto out = QString::fromUtf8(client.readAllStandardOutput());
    const auto detail = errorText(client.readAllStandardError());
    if (status != 0 || how != QProcess::NormalExit) {
        if (state == Running && !demo && out.trimmed().isEmpty()
            && detail == "portal: I/O error: timed out") {
            finish(PortalTimeout, tr("The screen picker didn’t respond. Try again, then choose a screen when prompted."));
            return;
        }
        finish(Error, detail.isEmpty() ? tr("The Freefall client exited before replying.") : detail);
        return;
    }
    if (!out.contains("brain verified: it is the brain this launch started")) {
        finish(Error, tr("Cannot verify the local Freefall service."));
        return;
    }
    if (state == Preparing) {
        // A call with no --text never creates a screen backend. Let the
        // authenticated v0.3 client name the recipients before any capture.
        const QString prefix = "hosted services the brain sends screen, text or audio to: ";
        for (const auto &line : out.split('\n')) {
            if (line.startsWith(prefix))
                services = line.mid(prefix.size()).trimmed();
            else if (line.startsWith("hosted services: none,"))
                services = tr("This computer only");
        }
        if (services.isEmpty() || services.contains("an unknown service", Qt::CaseInsensitive)
            || !out.contains("connected, no screen sent")) {
            finish(Error, tr("Cannot verify who would receive the screen."));
            return;
        }
        deadline.start(120000);
        update(Consent);
        return;
    }
    // The v0.3 client can exit successfully after a refused step or a stop.
    // Inspect command results only before the first model-supplied reply.
    const auto header = out.section("\nsay: ", 0, 0);
    const auto refusal = QRegularExpression("^c_[^ ]+ ok=false *(.*)$",
                                            QRegularExpression::MultilineOption).match(header);
    if (refusal.hasMatch()) {
        const auto reason = refusal.captured(1).trimmed().left(800);
        finish(Error, reason.isEmpty() ? tr("Freefall refused a step.") : reason);
    } else if (out.contains("\nstopped: Esc pressed twice")) {
        reset();
    } else {
        finish(Answer, answerText(out));
    }
}
