#include "Platform.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QWidget>
#include <QWindow>

#ifdef HAVE_KWINDOWSYSTEM
#include <KWindowEffects>
#include <KWindowSystem>
#endif
#ifdef HAVE_LAYERSHELLQT
#include <LayerShellQt/Window>
#endif

namespace Platform {

namespace {
QString g_activationToken;
const QString kAutostartName = QStringLiteral(SCREENING_APP_ID ".desktop");
}

bool isWayland() { return QGuiApplication::platformName().startsWith(QLatin1String("wayland")); }

bool isPlasma()
{
    static const bool plasma = [] {
        auto *bus = QDBusConnection::sessionBus().interface();
        return bus && bus->isServiceRegistered(QStringLiteral("org.kde.KWin")).value();
    }();
    return plasma;
}

bool isHyprland() { return qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE"); }

bool makeLayerSurface(QWidget *widget, QScreen *screen, Layer layer, Keyboard keyboard, bool fill, Qt::Edges anchors,
                      QMargins margins)
{
#ifdef HAVE_LAYERSHELLQT
    if (!isWayland())
        return false;
    widget->setAttribute(Qt::WA_NativeWindow);
    widget->winId(); // Creates the QWindow, which has to get its role before it's shown.
    return makeLayerWindow(widget->windowHandle(), screen, layer, keyboard, fill, anchors, margins);
#else
    Q_UNUSED(widget) Q_UNUSED(screen) Q_UNUSED(layer) Q_UNUSED(keyboard) Q_UNUSED(fill) Q_UNUSED(anchors)
    Q_UNUSED(margins)
    return false;
#endif
}

bool makeLayerWindow(QWindow *window, QScreen *screen, Layer layer, Keyboard keyboard, bool fill, Qt::Edges anchors,
                     QMargins margins)
{
#ifdef HAVE_LAYERSHELLQT
    if (!isWayland() || !window)
        return false;
    if (screen)
        window->setScreen(screen);
    auto *surface = LayerShellQt::Window::get(window);
    if (!surface)
        return false;
    surface->setScope(QStringLiteral("screening"));
    surface->setLayer(layer == Layer::Overlay ? LayerShellQt::Window::LayerOverlay : LayerShellQt::Window::LayerTop);
    switch (keyboard) {
    case Keyboard::None: surface->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone); break;
    case Keyboard::Exclusive: surface->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive); break;
    case Keyboard::OnDemand: surface->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand); break;
    }
    LayerShellQt::Window::Anchors edges;
    if (fill) {
        edges = LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom
                                              | LayerShellQt::Window::AnchorLeft | LayerShellQt::Window::AnchorRight);
        surface->setExclusiveZone(-1); // Cover panels too.
    } else {
        if (anchors & Qt::TopEdge) edges |= LayerShellQt::Window::AnchorTop;
        if (anchors & Qt::BottomEdge) edges |= LayerShellQt::Window::AnchorBottom;
        if (anchors & Qt::LeftEdge) edges |= LayerShellQt::Window::AnchorLeft;
        if (anchors & Qt::RightEdge) edges |= LayerShellQt::Window::AnchorRight;
        surface->setExclusiveZone(0);
        surface->setMargins(margins);
    }
    surface->setAnchors(edges);
    surface->setScreenConfiguration(LayerShellQt::Window::ScreenFromQWindow);
    return true;
#else
    Q_UNUSED(window) Q_UNUSED(screen) Q_UNUSED(layer) Q_UNUSED(keyboard) Q_UNUSED(fill) Q_UNUSED(anchors)
    Q_UNUSED(margins)
    return false;
#endif
}

bool setLayerMargins(QWidget *widget, QMargins margins)
{
#ifdef HAVE_LAYERSHELLQT
    if (QWindow *window = widget->windowHandle()) {
        if (auto *surface = LayerShellQt::Window::get(window)) {
            surface->setMargins(margins);
            window->requestUpdate();
            return true;
        }
    }
#else
    Q_UNUSED(widget) Q_UNUSED(margins)
#endif
    return false;
}

bool supportsBlurBehind()
{
#ifdef HAVE_KWINDOWSYSTEM
    return KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind);
#else
    return false;
#endif
}

void setBlurBehind(QWidget *widget, const QRegion &region)
{
#ifdef HAVE_KWINDOWSYSTEM
    if (QWindow *window = widget->windowHandle())
        KWindowEffects::enableBlurBehind(window, !region.isEmpty(), region);
#else
    Q_UNUSED(widget) Q_UNUSED(region)
#endif
}

void setActivationToken(const QString &token) { g_activationToken = token; }

void activate(QWidget *widget)
{
    widget->raise();
#ifdef HAVE_KWINDOWSYSTEM
    if (isWayland() && widget->windowHandle()) {
        if (!g_activationToken.isEmpty()) {
            KWindowSystem::setCurrentXdgActivationToken(g_activationToken);
            g_activationToken.clear();
        }
        KWindowSystem::activateWindow(widget->windowHandle());
    }
#endif
    widget->activateWindow();
}

bool reducesMotion()
{
    if (qEnvironmentVariableIsSet("SCREENING_REDUCE_MOTION"))
        return qEnvironmentVariable("SCREENING_REDUCE_MOTION") != QLatin1String("0");
    const QString kdeglobals = QStandardPaths::locate(QStandardPaths::GenericConfigLocation, QStringLiteral("kdeglobals"));
    if (kdeglobals.isEmpty())
        return false;
    QSettings settings(kdeglobals, QSettings::IniFormat);
    return settings.value(QStringLiteral("KDE/AnimationDurationFactor"), 1.0).toDouble() <= 0.0;
}

namespace {
QString userAutostartFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/") + kAutostartName;
}

QString systemAutostartFile()
{
    QStringList dirs = qEnvironmentVariable("XDG_CONFIG_DIRS").split(u':', Qt::SkipEmptyParts);
    if (dirs.isEmpty())
        dirs << QStringLiteral("/etc/xdg");
    for (const QString &dir : dirs) {
        const QString file = dir + QStringLiteral("/autostart/") + kAutostartName;
        if (QFile::exists(file))
            return file;
    }
    return {};
}

bool fileIsHidden(const QString &path)
{
    QSettings entry(path, QSettings::IniFormat);
    const QString hidden = entry.value(QStringLiteral("Desktop Entry/Hidden")).toString().toLower();
    return hidden == u"true";
}
}

namespace {
const QString kSystemdUnit = QStringLiteral("screening.service");

/// Runs systemctl --user with the arguments and returns its exit code, or -1 when it can't run.
int systemctlUser(const QStringList &args)
{
    const QString systemctl = QStandardPaths::findExecutable(QStringLiteral("systemctl"));
    if (systemctl.isEmpty())
        return -1;
    QProcess process;
    process.start(systemctl, QStringList{QStringLiteral("--user")} + args);
    if (!process.waitForFinished(5000))
        return -1;
    return process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
}

QString userUnitFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/systemd/user/") + kSystemdUnit;
}

/// The package installs the unit in /usr/lib/systemd/user. A build run from its build folder has none,
/// so write one into ~/.config/systemd/user that starts this binary.
void ensureSystemdUnit()
{
    if (systemctlUser({QStringLiteral("cat"), kSystemdUnit}) == 0)
        return;
    const QString path = userUnitFile();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    const QString content = QStringLiteral(
        "[Unit]\nDescription=Screening screenshot tool in the system tray\n"
        "PartOf=graphical-session.target\nAfter=graphical-session.target\n\n"
        "[Service]\nType=simple\nExecStart=%1 --tray\nRestart=on-failure\nRestartSec=3\n\n"
        "[Install]\nWantedBy=graphical-session.target\n").arg(QCoreApplication::applicationFilePath());
    file.write(content.toUtf8());
    file.close();
    systemctlUser({QStringLiteral("daemon-reload")});
}
}

bool desktopRunsXdgAutostart()
{
    static const QStringList honouring{
        QStringLiteral("KDE"), QStringLiteral("GNOME"), QStringLiteral("XFCE"), QStringLiteral("LXQt"),
        QStringLiteral("LXDE"), QStringLiteral("MATE"), QStringLiteral("X-Cinnamon"), QStringLiteral("Cinnamon"),
        QStringLiteral("Budgie"), QStringLiteral("Unity"), QStringLiteral("Pantheon"), QStringLiteral("Deepin"),
        QStringLiteral("COSMIC"), QStringLiteral("Enlightenment")};
    const QStringList desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(u':', Qt::SkipEmptyParts);
    for (const QString &desktop : desktops)
        if (honouring.contains(desktop, Qt::CaseInsensitive))
            return true;
    // UWSM and other systemd-managed sessions run XDG autostart through systemd-xdg-autostart-generator.
    return systemctlUser({QStringLiteral("is-active"), QStringLiteral("--quiet"), QStringLiteral("xdg-desktop-autostart.target")}) == 0;
}

bool launchesAtLogin()
{
    if (!desktopRunsXdgAutostart())
        return systemctlUser({QStringLiteral("is-enabled"), QStringLiteral("--quiet"), kSystemdUnit}) == 0;
    const QString user = userAutostartFile();
    if (QFile::exists(user))
        return !fileIsHidden(user);
    return !systemAutostartFile().isEmpty();
}

void setLaunchesAtLogin(bool enabled)
{
    if (!desktopRunsXdgAutostart()) {
        if (enabled) {
            ensureSystemdUnit();
            systemctlUser({QStringLiteral("enable"), kSystemdUnit});
        } else {
            systemctlUser({QStringLiteral("disable"), kSystemdUnit});
        }
        // Keep the XDG entry in step too, for the day this account logs in to a desktop that reads it.
    }
    const QString user = userAutostartFile();
    const bool hasSystemEntry = !systemAutostartFile().isEmpty();
    QFile::remove(user);
    if (enabled && hasSystemEntry)
        return; // The package's entry applies again.
    QDir().mkpath(QFileInfo(user).absolutePath());
    QFile file(user);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    QByteArray content = "[Desktop Entry]\nType=Application\nName=Screening\nExec=screening --tray\n"
                         "Icon=" SCREENING_APP_ID "\nX-KDE-autostart-phase=2\nNoDisplay=true\n";
    if (!enabled)
        content += "Hidden=true\n";
    file.write(content);
}

QString launchAtLoginNote()
{
    if (desktopRunsXdgAutostart())
        return {};
    const bool sessionTarget =
        systemctlUser({QStringLiteral("is-active"), QStringLiteral("--quiet"), QStringLiteral("graphical-session.target")}) == 0;
    if (sessionTarget)
        return {};
    if (isHyprland())
        return QObject::tr("This Hyprland session doesn't start graphical-session.target, so add this to hyprland.lua instead:\n"
                           "hl.on(\"hyprland.start\", function() hl.exec_cmd(\"screening --tray\") end)");
    return QObject::tr("This desktop doesn't run autostart entries. Start “screening --tray” from your compositor's startup commands.");
}

void openShortcutSettings()
{
    if (isPlasma()) {
        // Opens straight at Screening's entry in System Settings > Keyboard > Shortcuts.
        if (QProcess::startDetached(QStringLiteral("systemsettings"), {QStringLiteral("kcm_keys"), QStringLiteral("--args"), QStringLiteral(SCREENING_APP_ID ".desktop")}))
            return;
        if (QProcess::startDetached(QStringLiteral("kcmshell6"), {QStringLiteral("kcm_keys")}))
            return;
    }
    if (isHyprland()) {
        // Hyprland's shortcuts live in its config file.
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/hypr/");
        for (const QString &name : {QStringLiteral("hyprland.lua"), QStringLiteral("hyprland.conf")}) {
            if (QFile::exists(dir + name)) {
                QProcess::startDetached(QStringLiteral("xdg-open"), {dir + name});
                return;
            }
        }
    }
    QProcess::startDetached(QStringLiteral("xdg-open"), {QStringLiteral("settings://")});
}

QString shortcutSettingsHint()
{
    if (isHyprland())
        return QObject::tr("Bind keys in hyprland.lua, for example "
                           "hl.bind(\"Print\", hl.dsp.exec_cmd(\"screening --region\")).");
    if (isPlasma())
        return QObject::tr("Shortcuts are global and live in System Settings > Keyboard > Shortcuts > Screening, "
                           "so they work everywhere and can't clash with other apps.");
    return QObject::tr("Bind keys in your desktop's shortcut settings to the commands below, "
                       "for example Print to “screening --region”.");
}

}
