#pragma once

#include <QtQml/qqmlregistration.h>

#include <QFileSystemWatcher>
#include <QJsonObject>
#include <QPointer>
#include <QQuickWindow>
#include <QTimer>
#include <QTranslator>

namespace LayerShellQt { class Window; }

class Language final : public QTranslator {
public:
    QJsonObject strings;
    bool isEmpty() const override { return false; }
    QString translate(const char *, const char *source, const char *, int) const override;
};

class Desktop final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the launcher")
    Q_PROPERTY(QColor accent READ accent NOTIFY styleChanged)
    Q_PROPERTY(QColor background READ background NOTIFY styleChanged)
    Q_PROPERTY(QColor foreground READ foreground NOTIFY styleChanged)
    Q_PROPERTY(int rounding READ rounding NOTIFY styleChanged)
public:
    Desktop();
    void attach(QQuickWindow *window);
    void showBar();
    QColor accent() const { return accentColor; }
    QColor background() const { return baseColor; }
    QColor foreground() const { return textColor; }
    int rounding() const { return radius; }
    Q_INVOKABLE void moveBy(int x, int y);
    Q_INVOKABLE void rememberPosition();
    Q_INVOKABLE void copy(const QString &text);
signals:
    void styleChanged();
    void reopened();
private:
    void reload();
    void layout();
    QPointer<QQuickWindow> view;
    LayerShellQt::Window *layer = nullptr;
    QFileSystemWatcher watcher;
    QTimer changeTimer;
    Language language;
    QColor accentColor, baseColor, textColor;
    int radius = 0;
    QPoint offset{0, 42};
};
