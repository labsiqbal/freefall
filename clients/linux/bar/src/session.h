#pragma once

#include <QtQml/qqmlregistration.h>

#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <memory>

class Session final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the launcher")
    Q_PROPERTY(Phase phase READ phase NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString recipients READ recipients NOTIFY changed)
    Q_PROPERTY(bool isDemo READ isDemo NOTIFY changed)

public:
    enum Phase { Idle, Preparing, Consent, Running, Answer, Error };
    Q_ENUM(Phase)
    explicit Session(const QString &appImage);
    ~Session() override;

    Phase phase() const { return state; }
    QString message() const { return reply; }
    QString recipients() const { return services; }
    bool isDemo() const { return demo; }
    Q_INVOKABLE void ask(const QString &text, const QString &mode);
    Q_INVOKABLE void runDemo();
    Q_INVOKABLE void allowOnce();
    Q_INVOKABLE void reset();

signals:
    void changed();

private:
    void start(bool offline, const QString &text, const QString &mode);
    void launchClient(bool probe);
    void clientFinished(int status, QProcess::ExitStatus how);
    void finish(Phase phase, const QString &message = {});
    void update(Phase phase);

    QString executable, prompt, mode, url;
    std::unique_ptr<QTemporaryDir> home;
    QProcess brain, client;
    QTimer retry, deadline;
    quint16 port = 0;
    Phase state = Idle;
    QString reply, services;
    bool demo = false;
};
