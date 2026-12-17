#include "desktop.h"

#include <LayerShellQt/Window>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

namespace {
QString positionFile() {
    return QStandardPaths::writableLocation(QStandardPaths::StateLocation) + "/position.ini";
}

QByteArray readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}
}

Desktop::Desktop() {
    changeTimer.setInterval(120);
    changeTimer.setSingleShot(true);
    connect(&watcher, &QFileSystemWatcher::directoryChanged, this, [this] { changeTimer.start(); });
    connect(&watcher, &QFileSystemWatcher::fileChanged, this, [this] { changeTimer.start(); });
    connect(&changeTimer, &QTimer::timeout, this, &Desktop::reload);
    offset = QSettings(positionFile(), QSettings::IniFormat).value("offset", offset).toPoint();
    reload();
    QGuiApplication::installTranslator(&language);
}

void Desktop::reload() {
    const auto config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/omarchy";
    const auto current = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/omarchy/current";
    const auto languageFile = config + "/language";
    const auto colors = current + "/theme/colors.toml";
    const auto existing = watcher.files() + watcher.directories();
    if (!existing.isEmpty())
        watcher.removePaths(existing);
    for (const auto &path : {config, languageFile, current, current + "/theme", colors}) {
        if (QFileInfo::exists(path))
            watcher.addPath(path);
    }

    const auto palette = QString::fromUtf8(readFile(colors));
    const auto color = [&](const QString &name, QColor fallback) {
        const QRegularExpression re("^\\s*" + name + "\\s*=\\s*['\"](#[a-fA-F0-9]{6})['\"]",
                                    QRegularExpression::MultilineOption);
        auto value = QColor(re.match(palette).captured(1));
        return value.isValid() ? value : fallback;
    };
    accentColor = color("accent", QColor("#82aaff"));
    baseColor = color("background", QColor("#191d27"));
    textColor = color("bright_foreground", color("foreground", QColor("#edf1f9")));

    if (qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE")) {
        QProcess proc;
        proc.start("hyprctl", {"-j", "getoption", "decoration:rounding"});
        if (proc.waitForFinished(300))
            radius = qBound(0, QJsonDocument::fromJson(proc.readAllStandardOutput())
                            .object().value("int").toInt(), 22);
        else {
            proc.kill();
            proc.waitForFinished(300);
        }
    }

    auto code = QString::fromUtf8(readFile(languageFile)).trimmed();
    if (code.isEmpty())
        code = QLocale::system().name();
    const bool indonesian = code.section(QRegularExpression("[-_]"), 0, 0) == "id";
    language.strings = indonesian ? QJsonDocument::fromJson(readFile(":/id.json")).object() : QJsonObject{};
    emit styleChanged();
}

QString Language::translate(const char *, const char *source, const char *, int) const {
    return strings.value(QString::fromUtf8(source)).toString();
}

void Desktop::attach(QQuickWindow *window) {
    view = window;
    if (QGuiApplication::platformName().startsWith("wayland")) {
        using Layer = LayerShellQt::Window;
        layer = Layer::get(view);
        layer->setScope("freefall-bar");
        layer->setLayer(Layer::LayerOverlay);
        layer->setAnchors(Layer::Anchors(Layer::AnchorBottom) | Layer::AnchorLeft);
        layer->setExclusiveZone(-1);
        layer->setKeyboardInteractivity(Layer::KeyboardInteractivityOnDemand);
        layer->setActivateOnShow(false);
        layer->setWantsToBeOnActiveScreen(true);
    }
    connect(view, &QWindow::widthChanged, this, &Desktop::layout);
    connect(view, &QWindow::heightChanged, this, &Desktop::layout);
    connect(view, &QWindow::screenChanged, this, &Desktop::layout);
    connect(view->screen(), &QScreen::geometryChanged, this, &Desktop::layout);
    layout();
}

void Desktop::layout() {
    if (!view || !view->screen())
        return;
    const auto area = view->screen()->geometry();
    const int maxX = qMax(0, area.width() - view->width());
    const int maxY = qMax(0, area.height() - view->height());
    int left = qBound(0, maxX / 2 + offset.x(), maxX);
    int bottom = qBound(0, offset.y(), maxY);
    if (layer) {
        layer->setDesiredSize(view->size());
        layer->setMargins(QMargins(left, 0, 0, bottom));
    } else {
        view->setPosition(area.x() + left, area.y() + maxY - bottom);
    }
}

void Desktop::moveBy(int x, int y) {
    if (!view || !view->screen())
        return;
    const auto area = view->screen()->size() - view->size();
    const int maxX = qMax(0, area.width());
    const int center = maxX / 2;
    offset = QPoint(qBound(-center, offset.x() + x, maxX - center),
                    qBound(0, offset.y() - y, qMax(0, area.height())));
    layout();
}

void Desktop::rememberPosition() {
    QSettings(positionFile(), QSettings::IniFormat).setValue("offset", offset);
}

void Desktop::showBar() {
    emit reopened();
    if (view) {
        view->show();
        if (!layer) {
            view->raise();
            view->requestActivate();
        }
    }
}

void Desktop::copy(const QString &text) {
    QGuiApplication::clipboard()->setText(text);
}
