#include "app/Application.h"
#include "app/CommandLine.h"
#include "app/DBusInterface.h"
#include "app/Platform.h"
#include "editor/Glass.h"

#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QIcon>
#include <QTimer>

#include <cstdio>

namespace {

/// Sends this invocation to the instance that already runs. Returns the process exit code.
int forward(const CommandRequest &request)
{
    auto call = [](const QString &method, const QVariantList &args = {}, int timeout = 5000) {
        QDBusMessage message = QDBusMessage::createMethodCall(QString::fromLatin1(DBusInterface::serviceName),
            QString::fromLatin1(DBusInterface::objectPath), QString::fromLatin1(DBusInterface::serviceName), method);
        message.setArguments(args);
        return QDBusConnection::sessionBus().call(message, QDBus::Block, timeout);
    };
    // The launcher's activation token lets the running instance's next window take focus on Wayland.
    const QString token = qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
    if (!token.isEmpty())
        call(QStringLiteral("SetActivationToken"), {token});

    QDBusMessage reply;
    switch (request.command) {
    case CommandRequest::Command::Capture: {
        QVariantMap options = request.captureOptions();
        if (!token.isEmpty())
            options.insert(QStringLiteral("activation-token"), token);
        // Waits for the capture to finish, so scripts can use the file straight after.
        reply = call(QStringLiteral("Capture"), {toString(request.action), options}, 24 * 60 * 60 * 1000);
        if (reply.type() == QDBusMessage::ReplyMessage) {
            const QString path = reply.arguments().value(0).toString();
            if (!path.isEmpty())
                std::printf("%s\n", qPrintable(path));
            return 0;
        }
        break;
    }
    case CommandRequest::Command::OpenEditor:
        reply = call(QStringLiteral("OpenEditor"), {request.file});
        break;
    case CommandRequest::Command::Quit:
        reply = call(QStringLiteral("Quit"));
        return 0;
    case CommandRequest::Command::Tray:
        return 0; // Already running.
    case CommandRequest::Command::Default:
    case CommandRequest::Command::Settings:
        reply = call(QStringLiteral("ShowSettings"));
        break;
    }
    if (reply.type() == QDBusMessage::ErrorMessage) {
        std::fprintf(stderr, "screening: %s\n", qPrintable(reply.errorMessage()));
        return 1;
    }
    return 0;
}

}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("screening"));
    app.setApplicationDisplayName(QStringLiteral("Screening"));
    app.setApplicationVersion(QStringLiteral(SCREENING_VERSION));
    app.setDesktopFileName(QStringLiteral(SCREENING_APP_ID));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral(SCREENING_APP_ID)));
    app.setQuitOnLastWindowClosed(false);
    Dossier::loadFonts();

    CommandRequest request;
    QString error;
    if (!CommandLine::parse(app.arguments(), &request, &error)) {
        std::fprintf(stderr, "screening: %s\nTry “screening --help”.\n", qPrintable(error));
        return 2;
    }

    Application application;
    auto *bus = new DBusInterface(&application);
    if (!bus->registerOnBus())
        return forward(request);

    if (request.command == CommandRequest::Command::Quit)
        return 0; // Nothing was running.

    if (const QString token = qEnvironmentVariable("XDG_ACTIVATION_TOKEN"); !token.isEmpty()) {
        Platform::setActivationToken(token);
        qunsetenv("XDG_ACTIVATION_TOKEN");
    }

    // Started for one job (a shortcut with no instance running, or a script): do it and leave once the
    // last window closes. Started plainly, for the tray, or by D-Bus activation: stay in the tray.
    const bool oneShot = request.command == CommandRequest::Command::Capture || request.command == CommandRequest::Command::OpenEditor
        || request.command == CommandRequest::Command::Settings;
    if (oneShot) {
        QObject::connect(&application, &Application::idle, &app, &QCoreApplication::quit);
    } else {
        application.showTray();
        if (!application.hasTray()) {
            std::fprintf(stderr, "screening: no system tray found; running in the background. "
                                 "Use the shortcuts, “screening --settings” or “screening --quit”.\n");
        }
    }

    int exitCode = 0;
    QTimer::singleShot(0, &app, [&] {
        switch (request.command) {
        case CommandRequest::Command::Capture:
            application.capture(request, false, [&exitCode](const QString &path, const QString &error) {
                if (!path.isEmpty())
                    std::printf("%s\n", qPrintable(path));
                if (!error.isEmpty()) {
                    std::fprintf(stderr, "screening: %s\n", qPrintable(error));
                    exitCode = 1;
                }
            });
            break;
        case CommandRequest::Command::OpenEditor:
            application.openEditor(request.file, request.shadow.value_or(false), request.allTools);
            break;
        case CommandRequest::Command::Settings:
            application.showSettings();
            break;
        case CommandRequest::Command::Quit:
            QCoreApplication::quit();
            break;
        case CommandRequest::Command::Default:
        case CommandRequest::Command::Tray:
            break;
        }
    });
    const int code = app.exec();
    // Windows still waiting on deleteLater (the capture flash) must go while the Wayland connection is
    // up; left to static teardown they end in a protocol error and a non-zero exit after a good capture.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    return code != 0 ? code : exitCode;
}
