#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>
#include <functional>

/// Desktop notifications over org.freedesktop.Notifications. On Plasma a notification that carries a
/// file URL (the x-kde-urls hint) shows the screenshot as a thumbnail you can drag into other apps,
/// which is the Linux counterpart of the macOS floating thumbnail.
class Notifications : public QObject {
    Q_OBJECT
public:
    struct Action {
        QString id;
        QString label;
        std::function<void()> run;
    };

    static Notifications &instance();
    /// Returns false when no notification server is running.
    bool notify(const QString &summary, const QString &body, const QString &filePath = QString(),
                const QList<Action> &actions = {}, int timeoutMs = 6000);

private slots:
    void onActionInvoked(uint id, const QString &action);
    void onClosed(uint id, uint reason);

private:
    Notifications();
    QHash<uint, QList<Action>> m_actions;
};
