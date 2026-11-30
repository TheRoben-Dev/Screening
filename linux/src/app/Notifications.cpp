#include "Notifications.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QUrl>

namespace {
const QString kService = QStringLiteral("org.freedesktop.Notifications");
const QString kPath = QStringLiteral("/org/freedesktop/Notifications");
}

Notifications &Notifications::instance()
{
    static Notifications notifications;
    return notifications;
}

Notifications::Notifications()
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(kService, kPath, kService, QStringLiteral("ActionInvoked"), this, SLOT(onActionInvoked(uint,QString)));
    bus.connect(kService, kPath, kService, QStringLiteral("NotificationClosed"), this, SLOT(onClosed(uint,uint)));
}

bool Notifications::notify(const QString &summary, const QString &body, const QString &filePath,
                           const QList<Action> &actions, int timeoutMs)
{
    QStringList actionList;
    for (const Action &action : actions)
        actionList << action.id << action.label;

    QVariantMap hints;
    hints.insert(QStringLiteral("desktop-entry"), QStringLiteral(SCREENING_APP_ID));
    if (!filePath.isEmpty()) {
        const QString url = QUrl::fromLocalFile(filePath).toString();
        hints.insert(QStringLiteral("x-kde-urls"), QStringList{url}); // Plasma: thumbnail with drag and drop.
        hints.insert(QStringLiteral("image-path"), url);               // Everyone else: a preview image.
    }

    QDBusMessage message = QDBusMessage::createMethodCall(kService, kPath, kService, QStringLiteral("Notify"));
    message << QStringLiteral("Screening") << uint(0) << QStringLiteral(SCREENING_APP_ID) << summary << body
            << actionList << hints << timeoutMs;
    QDBusReply<uint> reply = QDBusConnection::sessionBus().call(message, QDBus::Block, 3000);
    if (!reply.isValid())
        return false;
    if (!actions.isEmpty())
        m_actions.insert(reply.value(), actions);
    return true;
}

void Notifications::onActionInvoked(uint id, const QString &actionId)
{
    const QList<Action> actions = m_actions.value(id);
    for (const Action &action : actions) {
        if (action.id == actionId && action.run) {
            action.run();
            break;
        }
    }
}

void Notifications::onClosed(uint id, uint) { m_actions.remove(id); }
