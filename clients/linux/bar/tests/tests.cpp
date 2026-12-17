#include "session.h"
#include "desktop.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QQuickItem>
#include <QClipboard>

class BarTests : public QObject {
    Q_OBJECT

    QString fixture = QFINDTESTDATA("fixture");
    QString nativeClient = QCoreApplication::applicationDirPath() + "/../freefall-bar-client";

    void capture(QQuickWindow *window, const QString &name) {
        auto dir = qEnvironmentVariable("FREEFALL_SHOTS");
        if (dir.isEmpty())
            return;
        QVERIFY(QDir().mkpath(dir));
        QTest::qWait(220);
        QVERIFY(window->grabWindow().save(dir + "/" + name + ".png"));
    }

private slots:
    void initTestCase() {
        qputenv("FREEFALL_PROVIDER", "chatgpt:");
    }

    void onlyTheApprovedPromptRuns() {
        Session session(fixture, fixture);
        const QString input = "Literal $(pwd) & --mode drive";
        session.ask(input, "guide");
        session.allowOnce(); // Enter pressed again during startup cannot consent.
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        QVERIFY(session.recipients().contains("Test provider"));
        session.ask("replace", "dry-run");
        session.runDemo();
        session.allowOnce();
        session.allowOnce();
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Answer, 3000);
        QCOMPARE(session.message(), "guide\nLiteral $(pwd) & --mode drive\nsecond line");
        session.ask("fail", "dry-run");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        session.allowOnce();
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Error, 3000);
        QCOMPARE(session.message(), "Portal denied access");
    }

    void unverifiedClientCannotGetConsent() {
        Session session(fixture, fixture);
        qputenv("BAR_TEST_UNVERIFIED", "1");
        session.ask("example", "guide");
        qunsetenv("BAR_TEST_UNVERIFIED");
        QTRY_VERIFY_WITH_TIMEOUT(session.phase() != Session::Preparing, 3000);
        QCOMPARE(session.phase(), Session::Error);
        session.allowOnce();
        QCOMPARE(session.phase(), Session::Error);
    }

    void unknownRecipientCannotGetConsent() {
        Session session(fixture, fixture);
        qputenv("BAR_TEST_SERVICE", "an unknown service");
        session.ask("example", "guide");
        qunsetenv("BAR_TEST_SERVICE");
        QTRY_VERIFY_WITH_TIMEOUT(session.phase() != Session::Preparing, 3000);
        QCOMPARE(session.phase(), Session::Error);
    }

    void rejectedStepDoesNotLookSuccessful() {
        Session session(fixture, fixture);
        session.ask("no-input", "dry-run");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        session.allowOnce();
        QTRY_VERIFY_WITH_TIMEOUT(session.phase() != Session::Running, 3000);
        QCOMPARE(session.phase(), Session::Error);
        QVERIFY(session.message().contains("target window unavailable"));
    }

    void stopAndRunAgain() {
        Session session(fixture, fixture);
        session.ask("hold", "guide");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        session.allowOnce();
        QCOMPARE(session.phase(), Session::Running);
        QTest::qWait(90);
        session.reset();
        QCOMPARE(session.phase(), Session::Idle);
        session.runDemo();
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Answer, 3000);
        QVERIFY(session.message().contains("offline"));
        session.reset();
        session.runDemo();
        session.reset();
        QTest::qWait(175);
        QCOMPARE(session.phase(), Session::Idle);
    }

    void portalTimeoutDoesNotReplayOrConsumeConsent() {
        Session session(fixture, fixture);
        session.ask("portal-timeout", "guide");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        session.allowOnce();
        QTRY_VERIFY_WITH_TIMEOUT(session.phase() != Session::Running, 3000);
        QVERIFY2(session.message().contains("screen", Qt::CaseInsensitive), qPrintable(session.message()));
        QCOMPARE(session.phase(), Session::PortalTimeout);
        QVERIFY(!session.canRestartPortal());
        session.restartPortal();
        QCOMPARE(session.phase(), Session::PortalTimeout);
        session.ask("provider-timeout", "guide");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        session.allowOnce();
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Error, 3000);
        QCOMPARE(session.message(), "provider: I/O error: timed out");
    }

    void screenWaitEndsWhenTheClientConnects() {
        Session session(fixture, fixture);
        session.ask("wait-for-reply", "guide");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        QVERIFY(!session.waitingForScreen());
        const auto before = qgetenv("XDG_SESSION_TYPE");
        qputenv("XDG_SESSION_TYPE", "wayland");
        session.allowOnce();
        if (before.isNull())
            qunsetenv("XDG_SESSION_TYPE");
        else
            qputenv("XDG_SESSION_TYPE", before);
        QVERIFY(session.waitingForScreen());
        QTRY_VERIFY_WITH_TIMEOUT(!session.waitingForScreen(), 3000);
        QCOMPARE(session.phase(), Session::Running);
        session.reset();
        QVERIFY(!session.waitingForScreen());
    }

    void barInteraction() {
        Session session(fixture, fixture, fixture);
        Desktop desktop;
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"desktop", QVariant::fromValue(&desktop)},
                                     {"session", QVariant::fromValue(&session)}});
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        desktop.attach(window);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto item = [window](const char *name) { return window->findChild<QQuickItem *>(name); };
        auto click = [&](const char *name) {
            auto *control = item(name);
            QVERIFY2(control && control->isVisible() && control->isEnabled(), name);
            // Switching between Retry and the confirmation changes Row's
            // implicit width. Finish its layout before mapping the next click.
            control->parentItem()->ensurePolished();
            auto pos = control->mapToScene(control->boundingRect().center()).toPoint();
            QVERIFY2(QRect(QPoint(), window->size()).contains(pos), name);
            QTest::mouseClick(window, Qt::LeftButton, {}, pos);
        };
        QVERIFY(item("prompt"));
        QVERIFY(window->height() <= 64 && window->width() <= 460);
        QCOMPARE(window->property("mode").toString(), "dry-run");
        capture(window, "bar");
        click("handle");
        QTRY_VERIFY(window->width() < 110);
        capture(window, "mini");
        click("handle");
        QTRY_VERIFY(window->width() > 300);
        click("mode");
        QTRY_VERIFY(window->height() > 120);
        capture(window, "menu");
        click("guide");
        QCOMPARE(window->property("mode").toString(), "guide");
        click("mode");
        click("demo");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Answer, 3000);
        capture(window, "demo");
        click("mode");
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(session.phase(), Session::Answer);
        QVERIFY(!window->property("menu").toBool());
        click("dismiss");
        QCOMPARE(session.phase(), Session::Idle);
        item("prompt")->setProperty("text", "Explain this message");
        click("submit");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        capture(window, "consent");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(session.phase(), Session::Consent);
        click("cancel");
        QCOMPARE(session.phase(), Session::Idle);
        QCOMPARE(item("prompt")->property("text").toString(), "Explain this message");
        click("submit");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        click("approve");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Answer, 3000);
        capture(window, "answer");
        click("copy");
        QCOMPARE(QGuiApplication::clipboard()->text(), session.message());
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(session.phase(), Session::Idle);
        item("prompt")->setProperty("text", "portal-timeout");
        click("submit");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        click("approve");
        QTRY_VERIFY_WITH_TIMEOUT(session.phase() != Session::Running, 3000);
        QCOMPARE(item("prompt")->property("text").toString(), "portal-timeout");
        QVERIFY(item("retry") && item("retry")->isVisible());
        QVERIFY(item("restartPortal") && item("restartPortal")->isVisible());
        capture(window, "timeout");
        click("restartPortal");
        QCOMPARE(session.phase(), Session::PortalTimeout);
        capture(window, "restart");
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(session.phase(), Session::PortalTimeout);
        click("retry");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        click("cancel");
        QCOMPARE(item("prompt")->property("text").toString(), "portal-timeout");
        click("submit");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        click("approve");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::PortalTimeout, 3000);
        click("restartPortal");
        click("confirmRestart");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Idle, 3000);
        QCOMPARE(item("prompt")->property("text").toString(), "portal-timeout");
        click("submit");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        click("cancel");
    }

    void restartIsLimitedToPickerFailure() {
        Session session(fixture, fixture, "/usr/bin/false");
        session.restartPortal();
        QCOMPARE(session.phase(), Session::Idle);
        session.ask("provider-timeout", "guide");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        session.allowOnce();
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Error, 3000);
        QVERIFY(!session.canRestartPortal());
        session.ask("portal-timeout", "guide");
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Consent, 3000);
        session.allowOnce();
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::PortalTimeout, 3000);
        QVERIFY(session.canRestartPortal());
        session.restartPortal();
        QCOMPARE(session.phase(), Session::RestartingPortal);
        session.ask("must not run", "guide");
        session.allowOnce();
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Error, 3000);
        QVERIFY(session.message().contains("restart"));
    }

    void keepBarOnScreen() {
        Desktop desktop;
        QQuickWindow window;
        desktop.attach(&window);
        const auto screen = window.screen()->geometry();
        for (int width : {425, 426}) {
            window.resize(width, 50);
            desktop.moveBy(-20000, -20000);
            QCOMPARE(window.position(), screen.topLeft());
            desktop.moveBy(20000, 20000);
            QCOMPARE(window.geometry().bottomRight(), screen.bottomRight());
        }
        window.resize(426, 290);
        QVERIFY(screen.contains(window.geometry()));
    }

    void isolatedHomeRetainsTheUsersCodex() {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        QVERIFY(QDir(home.path()).mkpath(".local/bin"));
        auto binary = home.path() + "/.local/bin/codex";
        QVERIFY(QFile::link("/usr/bin/false", binary));
        auto previous = qgetenv("HOME");
        qputenv("HOME", home.path().toUtf8());
        qputenv("FREEFALL_EXPECT_CODEX", binary.toUtf8());
        Session session(fixture, fixture);
        session.ask("example", "guide");
        qputenv("HOME", previous);
        qunsetenv("FREEFALL_EXPECT_CODEX");
        QTRY_VERIFY_WITH_TIMEOUT(session.phase() == Session::Consent || session.phase() == Session::Error, 3500);
        QVERIFY2(session.phase() == Session::Consent, qPrintable(session.message()));
    }

    void temporaryDisplayRoundTrip_data() {
        QTest::addColumn<QByteArray>("provider");
        QTest::addColumn<QString>("answer");
        QTest::newRow("spoken") << QByteArray("fake:demo")
                                << QString("This is a dry run. I plan every click and key, and post nothing.");
        QTest::newRow("summary-only") << QByteArray("fake:summary") << QString("The answer is 42.");
    }

    void temporaryDisplayRoundTrip() {
        if (!qEnvironmentVariableIsSet("FREEFALL_TEST_APPIMAGE") ||
            !qEnvironmentVariableIsSet("FREEFALL_XVFB") ||
            qEnvironmentVariable("DISPLAY") != qEnvironmentVariable("FREEFALL_XVFB") ||
            !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
            QSKIP("Use bin/test-xvfb for the isolated X11 end-to-end test.");
        QFETCH(QByteArray, provider);
        QFETCH(QString, answer);
        QTemporaryDir home;
        QVERIFY(home.isValid());
        QFile script(home.filePath("reply.txt"));
        QVERIFY(script.open(QIODevice::WriteOnly));
        QVERIFY(script.write("done \"The answer is 42.\"\n") > 0);
        script.close();
        auto previous = qgetenv("HOME");
        qputenv("HOME", home.path().toUtf8());
        qputenv("FREEFALL_PROVIDER", provider);
        qputenv("FREEFALL_FAKE_SCRIPT_FILE", script.fileName().toUtf8());
        Session session(qEnvironmentVariable("FREEFALL_TEST_APPIMAGE"), nativeClient);
        session.ask("hi", "dry-run");
        qputenv("HOME", previous);
        qunsetenv("FREEFALL_FAKE_SCRIPT_FILE");
        qputenv("FREEFALL_PROVIDER", "chatgpt:");
        QTRY_VERIFY_WITH_TIMEOUT(session.phase() == Session::Consent || session.phase() == Session::Error, 15000);
        QVERIFY2(session.phase() == Session::Consent, qPrintable(session.message()));
        QVERIFY(session.recipients().contains("computer"));
        session.allowOnce();
        QTRY_VERIFY_WITH_TIMEOUT(session.phase() == Session::Answer || session.phase() == Session::Error, 20000);
        QVERIFY2(session.phase() == Session::Answer, qPrintable(session.message()));
        QCOMPARE(session.message(), answer);
        QVERIFY(!QFileInfo::exists(home.path() + "/.freefall/client-consent.json"));
    }

    void missingRuntimeIsActionable() {
        Session session("/does/not/exist", fixture);
        session.runDemo();
        QTRY_COMPARE_WITH_TIMEOUT(session.phase(), Session::Error, 500);
        QVERIFY(session.message().contains("Freefall"));
        session.reset();
        QCOMPARE(session.phase(), Session::Idle);

        Session incomplete(fixture, "/does/not/exist");
        incomplete.ask("test", "dry-run");
        QCOMPARE(incomplete.phase(), Session::Error);
        QVERIFY(incomplete.message().contains("Linux client"));
    }

    void emptyPromptDoesNotLaunch() {
        Session session("/does/not/exist", fixture);
        session.ask("  \t ", "guide");
        session.allowOnce();
        QCOMPARE(session.phase(), Session::Idle);
    }

    void unsupportedModesNeverRun() {
        Session session("/does/not/exist", fixture);
        session.ask("do something", "drive");
        session.allowOnce();
        QCOMPARE(session.phase(), Session::Idle);
    }

    void realOfflineDemo() {
        if (!qEnvironmentVariableIsSet("FREEFALL_TEST_APPIMAGE"))
            QSKIP("Set FREEFALL_TEST_APPIMAGE to check the official Linux AppImage.");
        Session session(qEnvironmentVariable("FREEFALL_TEST_APPIMAGE"), nativeClient);
        session.runDemo();
        QTRY_VERIFY_WITH_TIMEOUT(session.phase() == Session::Answer || session.phase() == Session::Error, 8000);
        QVERIFY2(session.phase() == Session::Answer, qPrintable(session.message()));
        QVERIFY(session.isDemo());
        QVERIFY(session.message().contains("dry run"));
    }

    void realPreflightSendsNoText() {
        if (!qEnvironmentVariableIsSet("FREEFALL_TEST_APPIMAGE"))
            QSKIP("Set FREEFALL_TEST_APPIMAGE to check the official Linux AppImage.");
        Session session(qEnvironmentVariable("FREEFALL_TEST_APPIMAGE"), nativeClient);
        session.ask("example", "guide");
        QTRY_VERIFY_WITH_TIMEOUT(session.phase() == Session::Consent || session.phase() == Session::Error, 8000);
        QVERIFY2(session.phase() == Session::Consent, qPrintable(session.message()));
        QVERIFY(session.recipients().contains("OpenAI"));
        session.reset();
        QCOMPARE(session.phase(), Session::Idle);
        session.allowOnce();
        QCOMPARE(session.phase(), Session::Idle);
    }
};

QTEST_MAIN(BarTests)
#include "tests.moc"
