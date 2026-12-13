#include "Hyprland.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

namespace Hyprland {

namespace {
QString socketPath()
{
    const QString signature = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (signature.isEmpty())
        return {};
    // Hyprland moved its sockets from /tmp/hypr to $XDG_RUNTIME_DIR/hypr in 0.40.
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    for (const QString &base : {runtime + QStringLiteral("/hypr"), QStringLiteral("/tmp/hypr")}) {
        const QString path = base + u'/' + signature + QStringLiteral("/.socket.sock");
        if (QFile::exists(path))
            return path;
    }
    return {};
}

QByteArray viaSocket(const QByteArray &command)
{
    const QString path = socketPath();
    if (path.isEmpty())
        return {};
    QLocalSocket socket;
    socket.connectToServer(path);
    if (!socket.waitForConnected(500))
        return {};
    socket.write(command);
    if (!socket.waitForBytesWritten(500))
        return {};
    // Hyprland answers and closes the connection. Never hold it open: Hyprland serves the socket
    // synchronously and waits for us meanwhile.
    QByteArray answer;
    while (socket.state() == QLocalSocket::ConnectedState && socket.waitForReadyRead(1000))
        answer += socket.readAll();
    answer += socket.readAll();
    socket.abort();
    return answer;
}

QByteArray viaHyprctl(const QByteArray &command)
{
    const QString hyprctl = QStandardPaths::findExecutable(QStringLiteral("hyprctl"));
    if (hyprctl.isEmpty())
        return {};
    // "j/clients" → hyprctl -j clients
    QStringList args;
    QString rest = QString::fromUtf8(command);
    const int slash = rest.indexOf(u'/');
    if (slash > 0 && slash < 4) {
        if (rest.left(slash).contains(u'j'))
            args << QStringLiteral("-j");
        rest = rest.mid(slash + 1);
    }
    args << rest.split(u' ', Qt::SkipEmptyParts);
    QProcess process;
    process.start(hyprctl, args);
    if (!process.waitForFinished(2000) || process.exitCode() != 0)
        return {};
    return process.readAllStandardOutput();
}

QJsonArray array(const QByteArray &json)
{
    return QJsonDocument::fromJson(json).array();
}
}

bool running() { return qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE"); }

QByteArray request(const QByteArray &command)
{
    if (!running())
        return {};
    QByteArray answer = viaSocket(command);
    if (answer.trimmed().isEmpty())
        answer = viaHyprctl(command);
    return answer;
}

QList<Window> parseWindows(const QByteArray &clientsJson, const QByteArray &monitorsJson)
{
    struct Monitor {
        QString name;
        QPoint origin;
        QSet<qint64> shownWorkspaces;
    };
    QHash<qint64, Monitor> monitors;
    for (const QJsonValue &value : array(monitorsJson)) {
        const QJsonObject m = value.toObject();
        Monitor monitor;
        monitor.name = m.value(QLatin1String("name")).toString();
        monitor.origin = QPoint(m.value(QLatin1String("x")).toInt(), m.value(QLatin1String("y")).toInt());
        monitor.shownWorkspaces << qint64(m.value(QLatin1String("activeWorkspace")).toObject().value(QLatin1String("id")).toDouble());
        const qint64 special = qint64(m.value(QLatin1String("specialWorkspace")).toObject().value(QLatin1String("id")).toDouble());
        if (special != 0)
            monitor.shownWorkspaces << special;
        monitors.insert(qint64(m.value(QLatin1String("id")).toDouble()), monitor);
    }

    struct Candidate {
        Window window;
        bool special, fullscreen, pinned, floating;
        int focusHistory;
    };
    QList<Candidate> candidates;
    for (const QJsonValue &value : array(clientsJson)) {
        const QJsonObject c = value.toObject();
        if (!c.value(QLatin1String("mapped")).toBool(true) || c.value(QLatin1String("hidden")).toBool(false))
            continue;
        if (c.contains(QLatin1String("visible")) && !c.value(QLatin1String("visible")).toBool())
            continue;
        const auto it = monitors.constFind(qint64(c.value(QLatin1String("monitor")).toDouble(-1)));
        if (it == monitors.constEnd())
            continue;
        const qint64 workspace = qint64(c.value(QLatin1String("workspace")).toObject().value(QLatin1String("id")).toDouble());
        const bool pinned = c.value(QLatin1String("pinned")).toBool();
        if (!pinned && !it->shownWorkspaces.contains(workspace))
            continue;
        const QJsonArray at = c.value(QLatin1String("at")).toArray();
        const QJsonArray size = c.value(QLatin1String("size")).toArray();
        if (at.size() < 2 || size.size() < 2 || size[0].toInt() <= 0 || size[1].toInt() <= 0)
            continue;
        Candidate candidate;
        candidate.window.monitor = it->name;
        candidate.window.rect = QRect(QPoint(at[0].toInt(), at[1].toInt()) - it->origin, QSize(size[0].toInt(), size[1].toInt()));
        candidate.window.title = c.value(QLatin1String("title")).toString();
        candidate.window.windowClass = c.value(QLatin1String("class")).toString();
        candidate.special = workspace < 0;
        // "fullscreen" is a mode number in current Hyprland, a bool in older ones.
        const QJsonValue fullscreen = c.value(QLatin1String("fullscreen"));
        candidate.fullscreen = fullscreen.isBool() ? fullscreen.toBool() : fullscreen.toInt() > 0;
        candidate.pinned = pinned;
        candidate.floating = c.value(QLatin1String("floating")).toBool();
        candidate.focusHistory = c.value(QLatin1String("focusHistoryID")).toInt(1 << 20);
        candidates << candidate;
    }

    // Hyprland's IPC has no stacking order. This is how it stacks in practice: the special workspace
    // over the normal one, then fullscreen, pinned and floating windows over tiled ones, and among equals
    // the most recently focused on top.
    std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) {
        auto key = [](const Candidate &c) {
            return std::make_tuple(!c.special, !c.fullscreen, !c.pinned, !c.floating, c.focusHistory);
        };
        return key(a) < key(b);
    });
    QList<Window> windows;
    for (const Candidate &c : std::as_const(candidates))
        windows << c.window;
    return windows;
}

QList<Window> visibleWindows()
{
    if (!running())
        return {};
    const QByteArray monitors = request("j/monitors");
    const QByteArray clients = request("j/clients");
    return parseWindows(clients, monitors);
}

int windowRounding()
{
    const QJsonObject option = QJsonDocument::fromJson(request("j/getoption decoration:rounding")).object();
    return std::max(0, option.value(QLatin1String("int")).toInt());
}

}
