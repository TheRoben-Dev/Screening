#pragma once

#include <QMargins>
#include <QRegion>
#include <QString>

class QScreen;
class QWidget;
class QWindow;

/// Everything that differs between Plasma, other Wayland compositors and X11, in one place.
namespace Platform {
bool isWayland();
/// True on a Plasma session (KWin is on the session bus).
bool isPlasma();
/// True on a Hyprland session.
bool isHyprland();

enum class Layer { Overlay, Top };
enum class Keyboard { None, Exclusive, OnDemand };
/// Turns a not-yet-shown top-level widget into a layer-shell surface on Wayland, so it covers panels and
/// stays above normal windows. Returns false when layer-shell isn't available (X11, or no LayerShellQt);
/// the caller then falls back to a frameless stay-on-top window.
bool makeLayerSurface(QWidget *widget, QScreen *screen, Layer layer, Keyboard keyboard, bool fill,
                      Qt::Edges anchors = {}, QMargins margins = {});
bool makeLayerWindow(QWindow *window, QScreen *screen, Layer layer, Keyboard keyboard, bool fill,
                     Qt::Edges anchors = {}, QMargins margins = {});
/// Moves a layer surface made with makeLayerSurface (anchored top-left) by changing its margins.
bool setLayerMargins(QWidget *widget, QMargins margins);

/// Asks the compositor to blur what's behind a translucent window, in the given region (logical pixels).
void setBlurBehind(QWidget *window, const QRegion &region);
bool supportsBlurBehind();

/// An xdg-activation token handed over by whoever launched us (a global shortcut, the launcher, D-Bus).
/// The next window we show uses it, which is what lets the editor take focus right away on Wayland.
void setActivationToken(const QString &token);
/// Raises and focuses a window, spending the pending activation token if there is one.
void activate(QWidget *window);

/// Plasma's "Animation speed" set to instant, or a reduced-motion wish from the environment.
bool reducesMotion();

/// Starting at login. Desktops that run XDG autostart entries (Plasma, GNOME, Xfce…, or any session
/// started through UWSM) use the package's /etc/xdg/autostart/<id>.desktop, which the user turns off
/// with a Hidden=true override in ~/.config/autostart, as Plasma's own Autostart settings do.
/// Hyprland and other bare compositors ignore those entries, so there it's the systemd user unit
/// screening.service, enabled under graphical-session.target, which Hyprland starts by itself.
bool launchesAtLogin();
void setLaunchesAtLogin(bool enabled);
/// True when this desktop honours XDG autostart entries.
bool desktopRunsXdgAutostart();
/// Advice for when the toggle alone can't make Screening start at login here, or empty.
QString launchAtLoginNote();

/// Opens Plasma's shortcut settings at Screening's entry, or the generic shortcut settings elsewhere.
void openShortcutSettings();
QString shortcutSettingsHint();
}
