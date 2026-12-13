# Screening for Linux

> [!IMPORTANT]
> **This port was made with AI**, like the macOS app. Claude wrote it from the macOS source, built it and
> drove it on a virtual X11 desktop, but it has not yet run on a real Plasma Wayland session. See
> [Testing status](#testing-status).

The Linux version of Screening, made to be the system screenshot tool on KDE Plasma 6 (Wayland), and
to work on other desktops too. It matches the macOS app feature for feature where Linux allows it.

| macOS | Linux |
| --- | --- |
| Menu bar app | System tray app (StatusNotifierItem). Left click captures a selection, right click opens the menu |
| Carbon hotkeys, set in Settings | Plasma global shortcuts (kglobalaccel), set in System Settings; any desktop can bind the commands |
| ScreenCaptureKit | KWin ScreenShot2 on Plasma, grim on Hyprland and wlroots, xdg-desktop-portal elsewhere, X11 grab |
| Selection over a frozen screen | Same, as layer-shell overlays on every screen |
| Window picking | KWin's window picker on Plasma, Screening's own picker on Hyprland (portal dialog elsewhere) |
| Metal liquid ripple | The same shader in GLSL, on an OpenGL overlay |
| Liquid Glass toolbar | Glass drawn in Qt, with KWin blurring the desktop behind it |
| Floating thumbnail | A Plasma screenshot notification, draggable into other apps |
| Pin to screen | Layer-shell surface above windows; drag to move, Ctrl+scroll to resize |
| Vision text recognition | Tesseract, on-device |
| Tink sound | The sound theme's camera shutter; Liquid, Scanner and Instant Camera are the same files |
| Sparkle-style updater with .dmg | Release check with a link, off for packaged installs |

The editor works the same way: the same tools, keys (with Ctrl in place of ⌘), shadow, crop, undo,
everyday tools on the toolbar and the rest behind the chevron, Esc copies the image and closes, and the
editor takes keyboard focus as it opens.

## Build

Needs CMake 3.22+, a C++20 compiler and Qt 6.4+ (Widgets, D-Bus, Network, Multimedia, OpenGL). On Plasma,
also install KF6 WindowSystem, KF6 GuiAddons and LayerShellQt; CMake reports which it found.

```bash
# Arch
sudo pacman -S --needed cmake ninja extra-cmake-modules qt6-base qt6-multimedia kwindowsystem kguiaddons layer-shell-qt

cmake -S linux -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
ctest --test-dir build
sudo cmake --install build
```

Install it (or use the Arch package) before relying on Plasma capture: KWin only serves the screenshot
API to apps with an installed desktop file. An uninstalled build falls back to the portal.

For Arch, `packaging/arch/PKGBUILD` builds a release and `PKGBUILD.local` builds a checkout.

On Hyprland (or sway, river and other wlroots compositors), also install `grim`: Screening captures through it
and needs no screenshot portal. Shortcuts and autostart for Hyprland are in
[docs/INTEGRATION.md](../docs/INTEGRATION.md#hyprland).

## Integrating it into a distribution

Everything a distribution hooks into (commands, the D-Bus API, shortcuts, autostart, system-wide default
settings, the packaged marker) is in [docs/INTEGRATION.md](../docs/INTEGRATION.md).

## Layout

```
linux/
  src/app/       Tray, command line, D-Bus API, settings, notifications, sounds, pins, updater, platform glue
  src/capture/   Capture backends, selection overlay, ripple shader, text recognition
  src/editor/    Model, annotations and export, canvas, glass toolbar, window
  data/          Desktop files, D-Bus service and interface, AppStream, icons, man page, example config
  packaging/     Arch PKGBUILDs
  tests/         Unit tests (model, rendering, shadow, settings fallback, command line)
```

The sounds are the macOS app's own files in `../Screening/Resources`, built into the binary.

## Testing status

**Checked:**

- The unit tests pass (Qt 6.4, GCC 13).
- On a virtual X11 desktop with a compositor: full-screen and selection captures through the command
  line and the running instance, the selection overlay, the ripple shader compiling and drawing, the
  editor's tools (arrow, rectangle, steps, text, highlight, blur, crop), the toolbar expanding, Esc,
  and the D-Bus properties.

**Not checked yet**, because no real Plasma session was available:

- KWin ScreenShot2 capture, its window picker and the restricted-interface check
- Layer-shell overlays, pins and messages, compositor blur, and focus through activation tokens
- Global shortcuts from kglobalaccel, the tray on a real panel, notifications with thumbnails
- Building against KF6 and LayerShellQt (the API calls were checked against their current headers;
  the `Linux` GitHub workflow builds against them on Arch)
- Sounds, fractional scaling and multiple screens
