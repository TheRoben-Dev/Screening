#include "DBusInterface.h"

#include "Application.h"
#include "CommandLine.h"
#include "Platform.h"
#include "Updater.h"
#include "capture/ScreenCapture.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFileInfo>

DBusInterface::DBusInterface(Application *app)
    : QObject(app)
    , m_app(app)
{
    connect(app, &Application::captureSaved, this, &DBusInterface::CaptureSaved);
    connect(app, &Application::captureCopied, this, &DBusInterface::CaptureCopied);
    connect(app, &Application::captureFailed, this, &DBusInterface::CaptureFailed);
}

bool DBusInterface::registerOnBus()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return true; // No session bus: run on our own.
    if (!bus.registerService(QString::fromLatin1(serviceName)))
        return false;
    bus.registerObject(QString::fromLatin1(objectPath), this,
                       QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals | QDBusConnection::ExportAllProperties);
    return true;
}

QString DBusInterface::version() const { return Updater::currentVersion(); }
QString DBusInterface::backend() const { return ScreenCapture::backendName(ScreenCapture::backend()); }
bool DBusInterface::packaged() const { return Updater::isPackaged(); }
bool DBusInterface::busy() const { return m_app->isBusy(); }

void DBusInterface::simple(const QString &mode)
{
    CommandRequest request;
    QString error;
    if (CommandRequest::fromCaptureOptions(mode, {}, &request, &error))
        m_app->capture(request);
}

void DBusInterface::CaptureRegion() { simple(QStringLiteral("region")); }
void DBusInterface::CaptureFullscreen() { simple(QStringLiteral("fullscreen")); }
void DBusInterface::CaptureWindow() { simple(QStringLiteral("window")); }
void DBusInterface::CaptureText() { simple(QStringLiteral("text")); }
void DBusInterface::CaptureClipboardOnly() { simple(QStringLiteral("clipboard-only")); }

QString DBusInterface::Capture(const QString &mode, const QVariantMap &options)
{
    CommandRequest request;
    QString error;
    if (!CommandRequest::fromCaptureOptions(mode, options, &request, &error)) {
        sendErrorReply(QDBusError::InvalidArgs, error);
        return {};
    }
    const QString token = options.value(QStringLiteral("activation-token")).toString();
    if (!token.isEmpty())
        Platform::setActivationToken(token);

    if (!calledFromDBus()) {
        m_app->capture(request);
        return {};
    }
    setDelayedReply(true);
    const QDBusMessage call = message();
    QDBusConnection bus = connection();
    m_app->capture(request, false, [call, bus](const QString &path, const QString &error) mutable {
        if (!error.isEmpty())
            bus.send(call.createErrorReply(QStringLiteral("io.github.theroben.Screening.Error.Failed"), error));
        else
            bus.send(call.createReply(path));
    });
    return {};
}

void DBusInterface::OpenEditor(const QString &path)
{
    if (!QFileInfo::exists(path)) {
        sendErrorReply(QDBusError::InvalidArgs, QStringLiteral("No such file: %1").arg(path));
        return;
    }
    m_app->openEditor(path, false, false);
}

void DBusInterface::ShowSettings() { m_app->showSettings(); }

void DBusInterface::SetActivationToken(const QString &token) { Platform::setActivationToken(token); }

void DBusInterface::Quit() { m_app->quit(); }
