#include "ScreenCapture.h"

#include "SelectionOverlay.h"

#include <QCursor>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QFile>
#include <QGuiApplication>
#include <QRandomGenerator>
#include <QScreen>
#include <QThread>
#include <QUrl>

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <memory>

namespace {
const QString kKWinService = QStringLiteral("org.kde.KWin");
const QString kKWinPath = QStringLiteral("/org/kde/KWin/ScreenShot2");
const QString kKWinInterface = QStringLiteral("org.kde.KWin.ScreenShot2");

/// Set when KWin turns us down (an uninstalled development build), so later captures go straight to the portal.
bool g_kwinRefused = false;

/// Reads a pipe to its end on a worker thread, giving up after a few idle seconds.
QByteArray readAll(int fd)
{
    QByteArray data;
    char buffer[1 << 16];
    pollfd p{fd, POLLIN, 0};
    while (true) {
        const int ready = ::poll(&p, 1, 5000);
        if (ready <= 0)
            break;
        const ssize_t n = ::read(fd, buffer, sizeof buffer);
        if (n > 0)
            data.append(buffer, n);
        else if (n == 0 || errno != EINTR)
            break;
    }
    ::close(fd);
    return data;
}
}

// MARK: Portal request

/// Waits for the portal's Response signal on one request object.
class PortalRequest : public QObject {
    Q_OBJECT
public:
    std::function<void(uint, QVariantMap)> onResponse;
public slots:
    void response(uint code, const QVariantMap &results)
    {
        if (onResponse)
            onResponse(code, results);
        deleteLater();
    }
};

// MARK: Backend

ScreenCapture::Backend ScreenCapture::backend()
{
    const QString forced = qEnvironmentVariable("SCREENING_CAPTURE_BACKEND").toLower();
    if (forced == u"kwin") return Backend::KWin;
    if (forced == u"portal") return Backend::Portal;
    if (forced == u"x11") return Backend::X11;

    if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
        return Backend::X11;
    if (!g_kwinRefused) {
        auto *bus = QDBusConnection::sessionBus().interface();
        if (bus && bus->isServiceRegistered(kKWinService).value())
            return Backend::KWin;
    }
    return Backend::Portal;
}

QString ScreenCapture::backendName(Backend backend)
{
    switch (backend) {
    case Backend::KWin: return QStringLiteral("KWin ScreenShot2");
    case Backend::Portal: return QStringLiteral("xdg-desktop-portal");
    case Backend::X11: return QStringLiteral("X11");
    }
    return {};
}

ScreenCapture::ScreenCapture(QObject *parent)
    : QObject(parent)
{
}

void ScreenCapture::capture(CaptureMode mode, const Done &done)
{
    switch (mode) {
    case CaptureMode::Area: captureArea(done); break;
    case CaptureMode::Display: captureDisplay(done); break;
    case CaptureMode::Window: captureWindow(done); break;
    }
}

QScreen *ScreenCapture::screenMatching(const QImage &image)
{
    // Prefer the screen under the pointer when two screens share a size.
    QScreen *pointer = QGuiApplication::screenAt(QCursor::pos());
    auto matches = [&](QScreen *s) {
        const QSize native = (QSizeF(s->geometry().size()) * s->devicePixelRatio()).toSize();
        return qAbs(native.width() - image.width()) <= 2 && qAbs(native.height() - image.height()) <= 2;
    };
    if (pointer && matches(pointer))
        return pointer;
    for (QScreen *s : QGuiApplication::screens())
        if (matches(s))
            return s;
    return pointer ? pointer : QGuiApplication::primaryScreen();
}

// MARK: KWin

void ScreenCapture::kwinCall(const QString &method, const QVariantList &leading, const QVariantMap &options,
                             const std::function<void(QImage, QVariantMap, QString, bool)> &done)
{
    int fds[2];
    if (::pipe2(fds, O_CLOEXEC) != 0) {
        done({}, {}, QStringLiteral("Couldn’t create a pipe for the screenshot"), false);
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(kKWinService, kKWinPath, kKWinInterface, method);
    QVariantList args = leading;
    args << options;
    {
        QDBusUnixFileDescriptor writeEnd(fds[1]); // Duplicates the descriptor.
        ::close(fds[1]);
        args << QVariant::fromValue(writeEnd);
        message.setArguments(args);
    }
    const int readFd = fds[0];
    // Interactive picks wait on the user, so give them all the time they need.
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 24 * 60 * 60 * 1000), this);
    message = QDBusMessage(); // Release our copy of the write end, or the pipe never reaches its end.
    args.clear();

    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, readFd, done] {
        watcher->deleteLater();
        QDBusPendingReply<QVariantMap> reply = *watcher;
        if (reply.isError()) {
            ::close(readFd);
            const QString name = reply.error().name();
            if (name.contains(QLatin1String("Cancelled"))) {
                done({}, {}, {}, true);
                return;
            }
            if (name.contains(QLatin1String("NoAuthorized")) || name.contains(QLatin1String("AccessDenied"))) {
                // Not installed with our .desktop file, so KWin doesn't know us. The portal still works.
                g_kwinRefused = true;
            }
            done({}, {}, reply.error().message(), false);
            return;
        }
        const QVariantMap results = reply.value();
        QThread *thread = QThread::create([this, readFd, results, done] {
            const QByteArray data = readAll(readFd);
            QMetaObject::invokeMethod(this, [data, results, done] {
                const QString type = results.value(QStringLiteral("type")).toString();
                if (!type.isEmpty() && type != u"raw") {
                    done({}, results, QStringLiteral("KWin sent an unexpected image type: %1").arg(type), false);
                    return;
                }
                const int width = results.value(QStringLiteral("width")).toInt();
                const int height = results.value(QStringLiteral("height")).toInt();
                const int stride = results.value(QStringLiteral("stride")).toInt();
                const auto format = QImage::Format(results.value(QStringLiteral("format")).toUInt());
                if (width <= 0 || height <= 0 || stride <= 0 || data.size() < qsizetype(stride) * height) {
                    done({}, results, QStringLiteral("KWin sent an incomplete image"), false);
                    return;
                }
                QImage image = QImage(reinterpret_cast<const uchar *>(data.constData()), width, height, stride, format).copy();
                done(image, results, {}, false);
            }, Qt::QueuedConnection);
        });
        connect(thread, &QThread::finished, thread, &QObject::deleteLater);
        thread->start();
    });
}

// MARK: Portal

void ScreenCapture::portalScreenshot(bool interactive, const std::function<void(QImage, QString, bool)> &done)
{
    auto bus = QDBusConnection::sessionBus();
    const QString token = QStringLiteral("screening%1").arg(QRandomGenerator::global()->generate());
    QString sender = bus.baseService().mid(1);
    sender.replace(u'.', u'_');
    const QString requestPath = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);

    auto *request = new PortalRequest;
    request->setParent(this);
    request->onResponse = [done](uint code, const QVariantMap &results) {
        if (code == 1) { // Cancelled by the user.
            done({}, {}, true);
            return;
        }
        if (code != 0) {
            done({}, QObject::tr("The screenshot portal refused the request."), false);
            return;
        }
        const QString path = QUrl(results.value(QStringLiteral("uri")).toString()).toLocalFile();
        QImage image(path);
        // The portal writes a file for our request only; we keep our own copy, so don't leave a duplicate.
        if (!path.isEmpty())
            QFile::remove(path);
        if (image.isNull())
            done({}, QObject::tr("The screenshot portal returned no image."), false);
        else
            done(image, {}, false);
    };
    // Subscribe before calling, so a fast answer can't slip past.
    bus.connect(QStringLiteral("org.freedesktop.portal.Desktop"), requestPath, QStringLiteral("org.freedesktop.portal.Request"),
                QStringLiteral("Response"), request, SLOT(response(uint,QVariantMap)));

    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"), QStringLiteral("org.freedesktop.portal.Screenshot"), QStringLiteral("Screenshot"));
    QVariantMap options{{QStringLiteral("handle_token"), token},
                        {QStringLiteral("interactive"), interactive},
                        {QStringLiteral("modal"), interactive}};
    message << QString() << options;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, request, done] {
        watcher->deleteLater();
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        if (reply.isError()) {
            request->deleteLater();
            done({}, QObject::tr("No screenshot portal is available (%1). Install xdg-desktop-portal and a backend for your desktop.")
                         .arg(reply.error().message()), false);
        }
    });
}

QList<FrozenScreen> ScreenCapture::splitDesktop(const QImage &desktop) const
{
    // The portal hands back the whole desktop as one picture. Cut it along the screens' geometry.
    QRect virtualGeometry;
    for (QScreen *s : QGuiApplication::screens())
        virtualGeometry |= s->geometry();
    const qreal ratio = virtualGeometry.width() > 0 ? qreal(desktop.width()) / virtualGeometry.width() : 1.0;
    QList<FrozenScreen> list;
    for (QScreen *s : QGuiApplication::screens()) {
        const QRectF g = QRectF(s->geometry()).translated(-virtualGeometry.topLeft());
        const QRect pixels = QRectF(g.x() * ratio, g.y() * ratio, g.width() * ratio, g.height() * ratio).toRect();
        FrozenScreen frozen;
        frozen.screen = s;
        frozen.image = desktop.copy(pixels);
        frozen.scale = ratio;
        list << frozen;
    }
    return list;
}

// MARK: Freezing

void ScreenCapture::freezeScreens(const Frozen &done)
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    switch (backend()) {
    case Backend::KWin: {
        auto results = std::make_shared<QList<FrozenScreen>>();
        auto remaining = std::make_shared<int>(screens.size());
        auto failure = std::make_shared<QString>();
        for (QScreen *screen : screens) {
            QPointer<QScreen> guarded(screen);
            kwinCall(QStringLiteral("CaptureScreen"), {screen->name()},
                     {{QStringLiteral("native-resolution"), true}, {QStringLiteral("include-cursor"), false}},
                     [this, guarded, results, remaining, failure, done](QImage image, QVariantMap info, QString error, bool) {
                         if (!image.isNull() && guarded) {
                             FrozenScreen frozen;
                             frozen.screen = guarded;
                             frozen.image = image;
                             frozen.scale = info.value(QStringLiteral("scale"),
                                 qreal(image.width()) / std::max(1, guarded->geometry().width())).toDouble();
                             results->append(frozen);
                         } else if (!error.isEmpty()) {
                             *failure = error;
                         }
                         if (--*remaining > 0)
                             return;
                         if (results->isEmpty() && g_kwinRefused) {
                             freezeScreens(done); // Try again through the portal.
                             return;
                         }
                         done(*results, results->isEmpty() ? *failure : QString());
                     });
        }
        break;
    }
    case Backend::Portal:
        portalScreenshot(false, [this, done](QImage image, QString error, bool) {
            done(image.isNull() ? QList<FrozenScreen>() : splitDesktop(image), error);
        });
        break;
    case Backend::X11: {
        QList<FrozenScreen> list;
        for (QScreen *screen : screens) {
            FrozenScreen frozen;
            frozen.screen = screen;
            frozen.image = screen->grabWindow(0).toImage();
            frozen.scale = qreal(frozen.image.width()) / std::max(1, screen->geometry().width());
            list << frozen;
        }
        done(list, list.isEmpty() ? tr("Couldn’t read the screen.") : QString());
        break;
    }
    }
}

// MARK: Modes

void ScreenCapture::captureArea(const Done &done)
{
    freezeScreens([done](QList<FrozenScreen> screens, const QString &error) {
        if (screens.isEmpty()) {
            done(std::nullopt, error);
            return;
        }
        SelectionOverlay::run(screens, [screens, done](std::optional<SelectionOverlay::Result> result) {
            if (!result) {
                done(std::nullopt, {});
                return;
            }
            const FrozenScreen &frozen = screens.at(result->screenIndex);
            const QRect logical = result->rect;
            const qreal s = frozen.scale;
            const QRect pixels = QRectF(logical.x() * s, logical.y() * s, logical.width() * s, logical.height() * s)
                                     .toAlignedRect().intersected(frozen.image.rect());
            Screenshot shot;
            shot.image = frozen.image.copy(pixels);
            shot.scale = s;
            shot.screen = frozen.screen;
            shot.screenRect = logical;
            shot.backdrop = frozen.image;
            shot.cornerRadius = 12;
            done(shot, {});
        });
    });
}

void ScreenCapture::captureDisplay(const Done &done)
{
    auto finish = [done](const QImage &image, QScreen *screen, qreal scale) {
        Screenshot shot;
        shot.image = image;
        shot.scale = scale;
        shot.screen = screen;
        if (screen)
            shot.screenRect = QRect(QPoint(0, 0), screen->geometry().size());
        shot.backdrop = image;
        done(shot, {});
    };
    switch (backend()) {
    case Backend::KWin:
        kwinCall(QStringLiteral("CaptureActiveScreen"), {},
                 {{QStringLiteral("native-resolution"), true}, {QStringLiteral("include-cursor"), false}},
                 [this, done, finish](QImage image, QVariantMap info, QString error, bool cancelled) {
                     if (image.isNull()) {
                         if (g_kwinRefused) captureDisplay(done);
                         else done(std::nullopt, cancelled ? QString() : error);
                         return;
                     }
                     QScreen *screen = screenMatching(image);
                     const qreal scale = info.value(QStringLiteral("scale"), screen ? screen->devicePixelRatio() : 1.0).toDouble();
                     finish(image, screen, scale);
                 });
        break;
    case Backend::Portal:
    case Backend::X11:
        freezeScreens([done, finish](QList<FrozenScreen> screens, const QString &error) {
            if (screens.isEmpty()) {
                done(std::nullopt, error);
                return;
            }
            QScreen *pointer = QGuiApplication::screenAt(QCursor::pos());
            FrozenScreen chosen = screens.first();
            for (const FrozenScreen &s : screens)
                if (s.screen == pointer)
                    chosen = s;
            finish(chosen.image, chosen.screen, chosen.scale);
        });
        break;
    }
}

void ScreenCapture::captureWindow(const Done &done)
{
    switch (backend()) {
    case Backend::KWin:
        // KWin's own picker: hover highlights a window, click takes it, Esc cancels.
        kwinCall(QStringLiteral("CaptureInteractive"), {uint(0)},
                 {{QStringLiteral("native-resolution"), true}, {QStringLiteral("include-decoration"), true},
                  {QStringLiteral("include-shadow"), false}, {QStringLiteral("include-cursor"), false}},
                 [this, done](QImage image, QVariantMap info, QString error, bool cancelled) {
                     if (image.isNull()) {
                         if (g_kwinRefused) captureWindow(done);
                         else done(std::nullopt, cancelled ? QString() : error);
                         return;
                     }
                     Screenshot shot;
                     shot.image = image;
                     QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
                     shot.scale = info.value(QStringLiteral("scale"), screen ? screen->devicePixelRatio() : 1.0).toDouble();
                     shot.screen = screen;
                     done(shot, {});
                 });
        break;
    case Backend::Portal:
        // The portal's interactive dialog lets the user pick a window or a screen.
        portalScreenshot(true, [done](QImage image, QString error, bool cancelled) {
            if (image.isNull()) {
                done(std::nullopt, cancelled ? QString() : error);
                return;
            }
            Screenshot shot;
            shot.image = image;
            QScreen *screen = QGuiApplication::primaryScreen();
            shot.scale = screen ? screen->devicePixelRatio() : 1.0;
            shot.screen = screen;
            done(shot, {});
        });
        break;
    case Backend::X11:
        // Without a compositor API to name windows, a drawn selection stands in.
        captureArea(done);
        break;
    }
}

#include "ScreenCapture.moc"
