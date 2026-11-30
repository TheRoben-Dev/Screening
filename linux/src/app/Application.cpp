#include "Application.h"

#include "Floating.h"
#include "ImageOutput.h"
#include "Notifications.h"
#include "Platform.h"
#include "Settings.h"
#include "SettingsDialog.h"
#include "Shadow.h"
#include "Sound.h"
#include "Updater.h"
#include "capture/CaptureFlash.h"
#include "capture/ScreenCapture.h"
#include "capture/TextRecognizer.h"
#include "editor/EditorWindow.h"
#include "editor/Icons.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMenu>
#include <QPainter>
#include <QScreen>
#include <QSystemTrayIcon>
#include <QUrl>

namespace {
Application *g_instance = nullptr;
}

Application *Application::instance() { return g_instance; }

Application::Application(QObject *parent)
    : QObject(parent)
    , m_capture(new ScreenCapture(this))
{
    g_instance = this;
    m_countdownTimer.setInterval(1000);
    connect(&m_countdownTimer, &QTimer::timeout, this, [this] {
        if (--m_countdown > 0) {
            updateTrayIcon();
            return;
        }
        m_countdownTimer.stop();
        updateTrayIcon();
        rebuildMenu();
        if (auto run = std::exchange(m_afterCountdown, nullptr))
            run();
    });

    Updater &updater = Updater::instance();
    connect(&updater, &Updater::updateAvailable, this, [this](const QString &version, const QUrl &page, bool loud) {
        rebuildMenu();
        Notifications::instance().notify(tr("Screening %1 is available").arg(version),
            tr("You have %1. Open the release page to download it.").arg(Updater::currentVersion()), QString(),
            {{QStringLiteral("open"), tr("Open Release Page"), [page] { QDesktopServices::openUrl(page); }}},
            loud ? 0 : 10000);
    });
    connect(&updater, &Updater::upToDate, this, [] {
        GlassMessage::show(QObject::tr("Screening %1 is the latest version").arg(Updater::currentVersion()));
    });
    connect(&updater, &Updater::failed, this, [](const QString &message) {
        Notifications::instance().notify(QObject::tr("Couldn’t check for updates"), message);
    });
    if (!Updater::isPackaged() && Settings::instance().checksForUpdates())
        updater.startAutomaticChecks();
    connect(&Settings::instance(), &Settings::changed, this, [this] {
        if (Updater::isPackaged())
            return;
        if (Settings::instance().checksForUpdates()) Updater::instance().startAutomaticChecks();
        else Updater::instance().stopAutomaticChecks();
        rebuildMenu();
    });
    connect(qApp, &QGuiApplication::lastWindowClosed, this, &Application::checkIdle);
}

// MARK: Tray

void Application::showTray()
{
    if (m_tray || !QSystemTrayIcon::isSystemTrayAvailable())
        return;
    m_tray = new QSystemTrayIcon(this);
    m_menu = new QMenu;
    m_tray->setContextMenu(m_menu);
    m_tray->setToolTip(QStringLiteral("Screening"));
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        // A left click captures a selection, the quickest way in. The menu is on right click.
        if (reason == QSystemTrayIcon::Trigger)
            capture(CommandRequest{.command = CommandRequest::Command::Capture, .action = CaptureAction::Area}, true);
    });
    connect(m_menu, &QMenu::aboutToShow, this, &Application::rebuildMenu);
    rebuildMenu();
    updateTrayIcon();
    m_tray->show();
}

void Application::updateTrayIcon()
{
    if (!m_tray)
        return;
    if (m_countdown > 0 && m_countdownTimer.isActive()) {
        QPixmap pixmap(44, 44);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x0A, 0x84, 0xFF));
        p.drawEllipse(QRectF(2, 2, 40, 40));
        QFont font;
        font.setPixelSize(26);
        font.setBold(true);
        p.setFont(font);
        p.setPen(Qt::white);
        p.drawText(QRectF(0, 0, 44, 44), Qt::AlignCenter, QString::number(m_countdown));
        p.end();
        m_tray->setIcon(QIcon(pixmap));
        m_tray->setToolTip(tr("Screening: capturing in %n second(s)", nullptr, m_countdown));
        return;
    }
    // The themed symbolic icon follows the panel's colours; the drawn one is the fallback.
    QIcon icon = QIcon::fromTheme(QStringLiteral(SCREENING_APP_ID "-symbolic"));
    if (icon.isNull())
        icon = makeIcon(Icon::Camera, QApplication::palette().color(QPalette::WindowText), 22);
    m_tray->setIcon(icon);
    m_tray->setToolTip(QStringLiteral("Screening"));
}

void Application::rebuildMenu()
{
    if (!m_menu)
        return;
    m_menu->clear();
    const QColor ink = QApplication::palette().color(QPalette::WindowText);
    const QList<QPair<CaptureAction, Icon>> actions = {
        {CaptureAction::Area, Icon::Crop}, {CaptureAction::Window, Icon::Box}, {CaptureAction::Display, Icon::Camera},
        {CaptureAction::ClipboardOnly, Icon::Copy}, {CaptureAction::Text, Icon::Text}};
    for (const auto &[action, icon] : actions) {
        m_menu->addAction(makeIcon(icon, ink, 16), menuTitle(action), this, [this, action = action] {
            capture(CommandRequest{.command = CommandRequest::Command::Capture, .action = action}, true);
        });
    }
    QMenu *timer = m_menu->addMenu(tr("Timer"));
    if (m_countdownTimer.isActive()) {
        timer->addAction(tr("Cancel Timer"), this, &Application::cancelTimer);
    } else {
        for (CaptureAction action : {CaptureAction::Area, CaptureAction::Window, CaptureAction::Display}) {
            timer->addAction(tr("%1 in 5 Seconds").arg(menuTitle(action)), this, [this, action] {
                capture(CommandRequest{.command = CommandRequest::Command::Capture, .action = action, .delaySeconds = 5}, true);
            });
        }
    }
    m_menu->addSeparator();

    QStringList recents;
    for (const QString &path : Settings::instance().recents())
        if (QFileInfo::exists(path))
            recents << path;
    if (!recents.isEmpty()) {
        QMenu *recent = m_menu->addMenu(tr("Recent Screenshots"));
        for (const QString &path : recents) {
            // Saved files already carry any shadow, so don't add a second one.
            recent->addAction(QFileInfo(path).completeBaseName(), this, [this, path] { openEditor(path, false, false); });
        }
    }
    m_menu->addAction(tr("Open Screenshots Folder"), this, [] {
        const QString folder = Settings::instance().saveFolder();
        QDir().mkpath(folder);
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    });
    if (!Updater::isPackaged()) {
        const Updater &updater = Updater::instance();
        const QString title = updater.state() == Updater::State::Available
            ? tr("Get Screening %1…").arg(updater.availableVersion())
            : tr("Check for Updates…");
        m_menu->addAction(title, this, [] {
            Updater &u = Updater::instance();
            if (u.state() == Updater::State::Available) QDesktopServices::openUrl(u.releasePage());
            else u.check(true);
        });
    }
    m_menu->addAction(QIcon::fromTheme(QStringLiteral("configure")), tr("Settings…"), this, &Application::showSettings);
    m_menu->addSeparator();
    m_menu->addAction(QIcon::fromTheme(QStringLiteral("application-exit")), tr("Quit Screening"), this, &Application::quit);
}

// MARK: Capture

void Application::cancelTimer()
{
    m_countdownTimer.stop();
    m_countdown = 0;
    m_afterCountdown = nullptr;
    updateTrayIcon();
    rebuildMenu();
}

void Application::capture(const CommandRequest &request, bool fromMenu, const Done &done)
{
    if (m_busy || m_countdownTimer.isActive()) {
        if (done) done({}, tr("A capture is already in progress."));
        return;
    }
    if (request.delaySeconds > 0) {
        CommandRequest now = request;
        now.delaySeconds = 0;
        m_countdown = request.delaySeconds;
        m_afterCountdown = [this, now, done] { startCapture(now, false, done); };
        m_countdownTimer.start();
        updateTrayIcon();
        rebuildMenu();
        if (!m_tray)
            GlassMessage::show(tr("Capturing in %n second(s)", nullptr, request.delaySeconds));
        return;
    }
    startCapture(request, fromMenu, done);
}

void Application::startCapture(const CommandRequest &request, bool fromMenu, const Done &done)
{
    m_busy = true;
    CaptureFlash::cancel();
    const Settings &settings = Settings::instance();
    CaptureMode mode = CaptureMode::Area;
    switch (request.action) {
    case CaptureAction::Area: case CaptureAction::Text: mode = CaptureMode::Area; break;
    case CaptureAction::Window: mode = CaptureMode::Window; break;
    case CaptureAction::Display: mode = CaptureMode::Display; break;
    case CaptureAction::ClipboardOnly: mode = settings.clipboardMode(); break;
    }
    // Let the tray menu finish fading, so it isn't in the shot.
    QTimer::singleShot(fromMenu ? 300 : 0, this, [this, mode, request, done] {
        m_capture->capture(mode, [this, request, done](std::optional<Screenshot> shot, const QString &error) {
            if (!shot) {
                if (!error.isEmpty()) {
                    Notifications::instance().notify(tr("Couldn’t take the screenshot"), error);
                    emit captureFailed(error);
                }
                finish(done, {}, error);
                return;
            }
            deliver(request, *shot, done);
        });
    });
}

void Application::deliver(const CommandRequest &request, const Screenshot &shot, const Done &done)
{
    const Settings &settings = Settings::instance();
    // Right away, like a shutter, rather than after the encoding finishes.
    Sound::play(settings.captureSound());
    const bool animates = settings.playsAnimation() && !shot.backdrop.isNull() && !shot.screenRect.isEmpty();
    if (animates)
        CaptureFlash::play(shot);

    if (request.action == CaptureAction::Text) {
        TextRecognizer::recognize(shot.image, [this, done](const QString &text, const QString &error) {
            if (!error.isEmpty()) {
                Notifications::instance().notify(tr("Couldn’t read the text"), error);
            } else if (text.isEmpty()) {
                GlassMessage::show(tr("No text found"));
            } else {
                Clipboard::copyText(text);
                GlassMessage::show(tr("Text copied"));
                emit captureCopied();
            }
            finish(done, {}, error);
        });
        return;
    }

    const bool shadowed = request.shadow.value_or(settings.addsShadow());
    QImage output = shadowed ? Shadow::apply(shot.image, shot.scale) : shot.image;
    Clipboard::copy(output);
    emit captureCopied();
    if (request.clipboardOnly || request.action == CaptureAction::ClipboardOnly) {
        finish(done, {}, {});
        return;
    }

    QString error, path;
    if (!request.output.isEmpty()) {
        const QFileInfo target(request.output);
        path = target.isDir() ? ImageFile::uniquePath(target.absoluteFilePath()) : target.absoluteFilePath();
        if (!ImageFile::write(output, path, &error))
            path.clear();
    } else {
        path = ImageFile::saveNew(output, settings.saveFolder(), &error);
    }
    if (path.isEmpty()) {
        Notifications::instance().notify(tr("Couldn’t save the screenshot"), error);
        emit captureFailed(error);
        finish(done, {}, error);
        return;
    }
    Settings::instance().addRecent(path);
    emit captureSaved(path);

    const AfterCapture after = request.after.value_or(settings.afterCapture());
    // The waves bend a frozen picture of the screen, so let them clear before a window opens.
    const int wait = animates && after != AfterCapture::Nothing ? CaptureFlash::settleTimeMs : 0;
    QTimer::singleShot(wait, this, [this, after, shot, path, shadowed, done] {
        switch (after) {
        case AfterCapture::Editor:
            // The editor gets the shot without its shadow, so the shadow stays removable.
            EditorWindow::open(shot, path, shadowed);
            break;
        case AfterCapture::Thumbnail:
            showThumbnail(shot, path, shadowed);
            break;
        case AfterCapture::Nothing:
            break;
        }
        finish(done, path, {});
    });
}

void Application::finish(const Done &done, const QString &path, const QString &error)
{
    m_busy = false;
    if (done)
        done(path, error);
    QTimer::singleShot(0, this, &Application::checkIdle);
}

void Application::showThumbnail(const Screenshot &shot, const QString &path, bool showsShadow)
{
    // Plasma shows a screenshot notification as a thumbnail that can be dragged into any app.
    const bool shown = Notifications::instance().notify(tr("Screenshot saved"), QFileInfo(path).fileName(), path,
        {{QStringLiteral("default"), tr("Edit"), [shot, path, showsShadow] { EditorWindow::open(shot, path, showsShadow); }},
         {QStringLiteral("edit"), tr("Edit"), [shot, path, showsShadow] { EditorWindow::open(shot, path, showsShadow); }},
         {QStringLiteral("pin"), tr("Pin"), [shot] { PinnedImage::pin(shot.image, shot.scale); }},
         {QStringLiteral("folder"), tr("Show in Folder"), [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath())); }}});
    if (!shown)
        GlassMessage::show(tr("Saved %1").arg(QFileInfo(path).fileName()));
}

void Application::openEditor(const QString &path, bool showsShadow, bool allTools)
{
    QImage image(path);
    if (image.isNull()) {
        Notifications::instance().notify(tr("Couldn’t open the image"), path);
        QTimer::singleShot(0, this, &Application::checkIdle);
        return;
    }
    Screenshot shot;
    shot.image = image;
    QScreen *screen = QGuiApplication::primaryScreen();
    shot.screen = screen;
    shot.scale = screen ? screen->devicePixelRatio() : 1.0;
    EditorWindow::open(shot, path, showsShadow, allTools);
}

void Application::showSettings()
{
    if (!m_settings)
        m_settings = new SettingsDialog;
    m_settings->show();
    Platform::activate(m_settings);
}

void Application::quit()
{
    CaptureFlash::cancel();
    QCoreApplication::quit();
}

void Application::checkIdle()
{
    if (m_busy || m_countdownTimer.isActive())
        return;
    for (QWidget *w : QApplication::topLevelWidgets())
        if (w->isVisible() && w->isWindow() && !(w->windowFlags() & Qt::ToolTip) && qobject_cast<QMenu *>(w) == nullptr)
            return;
    emit idle();
}
