#pragma once

#include "app/Types.h"

#include <QPointer>
#include <QObject>
#include <functional>
#include <optional>

/// One screen's frozen picture, for the selection overlay.
struct FrozenScreen {
    QPointer<QScreen> screen;
    QImage image; // Native pixels
    qreal scale = 1.0;
    /// Windows that can be picked on this screen, in logical pixels within it, topmost first.
    QList<QRect> windows;
};

/// Takes screenshots through the best route the session offers:
///
/// 1. KWin's org.kde.KWin.ScreenShot2 D-Bus API on Plasma. Native resolution per screen, KWin's own
///    window picker, no prompt. KWin only answers apps whose installed .desktop file lists the interface
///    under X-KDE-DBUS-Restricted-Interfaces, which ours does.
/// 2. grim on Hyprland and other wlroots compositors (wlr-screencopy): per output, native pixels, no
///    prompt, and it works without any xdg-desktop-portal backend. On Hyprland, windows to pick come
///    from Hyprland's IPC.
/// 3. xdg-desktop-portal's Screenshot portal on any other Wayland compositor.
/// 4. QScreen::grabWindow on X11.
///
/// SCREENING_CAPTURE_BACKEND=kwin|grim|portal|x11 forces one, for testing.
class ScreenCapture : public QObject {
    Q_OBJECT
public:
    enum class Backend { KWin, Grim, Portal, X11 };
    static Backend backend();
    static QString backendName(Backend backend);

    using Done = std::function<void(std::optional<Screenshot> shot, const QString &error)>;
    using Frozen = std::function<void(QList<FrozenScreen> screens, const QString &error)>;

    explicit ScreenCapture(QObject *parent = nullptr);
    /// Calls back with nothing and no error when the user cancels.
    void capture(CaptureMode mode, const Done &done);
    /// Every screen, as it is right now.
    void freezeScreens(const Frozen &done);

private:
    void captureArea(const Done &done);
    void captureDisplay(const Done &done);
    void captureWindow(const Done &done);
    void pickHyprlandWindow(const Done &done);
    static void pickFrom(const QList<FrozenScreen> &screens, bool windows, const Done &done);

    void kwinCall(const QString &method, const QVariantList &leading, const QVariantMap &options,
                  const std::function<void(QImage, QVariantMap, QString error, bool cancelled)> &done);
    void portalScreenshot(bool interactive, const std::function<void(QImage, QString error, bool cancelled)> &done);
    void grimFreeze(const Frozen &done);
    void grimWholeDesktop(const Frozen &done);
    QList<FrozenScreen> splitDesktop(const QImage &desktop) const;
    static QScreen *screenMatching(const QImage &image);
};
