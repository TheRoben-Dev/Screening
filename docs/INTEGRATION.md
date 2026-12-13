# Integrating Screening into a Linux distribution

This is the contract between Screening's Linux build and an operating system that ships it as its
screenshot tool, such as [Photon-Arch](https://github.com/TheRoben-Dev/Photon-Arch). Everything here is
stable across 1.x releases. Anything that changes it gets a note in the release.

Screening targets **KDE Plasma 6 on Wayland** first. It also runs on Hyprland and other wlroots compositors
(through grim), on other Wayland compositors (through xdg-desktop-portal) and on X11, with the differences
listed under [Capture backends](#capture-backends). [Hyprland](#hyprland) has its own section.

## At a glance

| Item | Value |
| --- | --- |
| App ID | `io.github.theroben.Screening` |
| Binary | `/usr/bin/screening` (must stay at the path the `.desktop` file's `Exec` resolves to, see [KWin](#kwin-screenshot2-plasma)) |
| D-Bus service | `io.github.theroben.Screening`, object `/io/github/theroben/Screening`, interface `io.github.theroben.Screening` |
| D-Bus activation | `/usr/share/dbus-1/services/io.github.theroben.Screening.service` runs `screening --tray` |
| Desktop file | `/usr/share/applications/io.github.theroben.Screening.desktop` |
| Global shortcuts | Same desktop file, also in `/usr/share/kglobalaccel/` |
| Autostart | `/etc/xdg/autostart/io.github.theroben.Screening.desktop` runs `screening --tray` |
| Autostart without XDG autostart | systemd user unit `/usr/lib/systemd/user/screening.service` (not enabled by the package) |
| User settings | `~/.config/screening/screening.conf` |
| System defaults | `/etc/xdg/screening/screening.conf` (not shipped; the distribution provides it) |
| Packaged marker | `/usr/share/screening/packaged` turns the self-updater off |
| AppStream | `/usr/share/metainfo/io.github.theroben.Screening.metainfo.xml` |
| Icons | `hicolor/{16..512}/apps/io.github.theroben.Screening.png`, `hicolor/symbolic/apps/io.github.theroben.Screening-symbolic.svg` |
| Man page | `screening(1)` |
| Arch package | `screening`, from `linux/packaging/arch/PKGBUILD` |

## Making Screening the system screenshot tool

On Plasma, installing the package is enough for the defaults below. A distribution only needs to:

1. **Install `screening` instead of `spectacle`**, or remove Spectacle's shortcuts. Both register `Print`
   with kglobalaccel, and whichever loads second loses it. Photon's `photon-desktop` meta package should
   depend on `screening` and not pull in `spectacle`.
2. Optionally ship `/etc/xdg/screening/screening.conf` with its own defaults (folder, sound, what happens
   after a capture). See [Settings](#settings).
3. Optionally preload `tesseract` and `tesseract-data-eng` for Capture Text.

### Default global shortcuts (Plasma)

Shipped as `X-KDE-Shortcuts` on the desktop file's actions. kglobalaccel picks them up from
`/usr/share/kglobalaccel/`, and users change them in **System Settings > Keyboard > Shortcuts > Screening**.

| Shortcut | Action | Command |
| --- | --- | --- |
| `Print` | Capture Selection | `screening --region` |
| `Shift+Print` | Capture Entire Screen | `screening --fullscreen` |
| `Meta+Print` | Capture Window | `screening --window` |
| `Ctrl+Print` | Copy to Clipboard Only | `screening --clipboard-only` |
| `Meta+Shift+T` | Capture Text | `screening --text` |

The simplest way to ship different defaults is to patch the `X-KDE-Shortcuts` lines in the installed
desktop file (a package hook, or a downstream patch). To preset them for new users instead, Plasma 6 keeps
desktop-file shortcuts in `kglobalshortcutsrc` under a `[services][<desktop file>]` group, keyed by the
action IDs `Region`, `Fullscreen`, `Window`, `ClipboardOnly` and `Text`. For example, in
`/etc/skel/.config/kglobalshortcutsrc`:

```ini
[services][io.github.theroben.Screening.desktop]
Region=Meta+Shift+S
Text=none
```

Check this on the target Plasma version: the file format belongs to kglobalaccel, not to Screening.

On other desktops, bind keys to the commands above in the desktop's own shortcut settings. Any binding
that runs the command works: a running instance receives it over D-Bus within milliseconds.

### Why commands are fast

There is one Screening process per session. It normally starts at login from the autostart entry and sits
in the system tray. `screening --region` and friends find it on the session bus, pass the request over,
and exit (or wait, see [Exit status](#exit-status)). If nothing is running, the command does the job
itself and leaves when its last window closes, so a shortcut works even with autostart off.

## Command line

```
screening [--region | --fullscreen | --window | --text | --clipboard-only]
          [--delay <s>] [--output <path>] [--after editor|thumbnail|nothing] [--shadow | --no-shadow]
screening [--open-editor] <file> [--shadow] [--all-tools]
screening --tray | --settings | --quit | --help | --version
```

| Option | Meaning |
| --- | --- |
| `-r`, `--region` | Drag out a selection on a frozen screen. Enter takes the whole screen, Esc or right-click cancels. |
| `-f`, `--fullscreen` | The active screen (Plasma) or the screen with the pointer. |
| `-w`, `--window` | Pick a window with KWin's picker (Plasma), Screening's own picker (Hyprland) or the portal's dialog. |
| `--text` | Select an area; its text goes to the clipboard. Needs `tesseract`. |
| `-c`, `--clipboard-only` | Copy only: no file and no editor. Alone, it uses the mode chosen in Settings; with a mode, that mode. |
| `-d`, `--delay <s>` | Wait first, 0 to 600 seconds. The tray icon counts down. |
| `-o`, `--output <path>` | Save to this PNG file, or a new file in this folder, instead of the screenshots folder. |
| `--after <action>` | `editor`, `thumbnail` or `nothing`, overriding Settings for this capture. |
| `--shadow`, `--no-shadow` | Force the drop shadow on or off for this capture. |
| `-e`, `--open-editor <file>` | Open an image in the editor. A bare file argument does the same (used by "Open With"). |
| `--tray` | Start in the tray and stay. Used by autostart and D-Bus activation. |
| `--settings` | Open Settings. Running `screening` with no options does this when it's already running. |
| `--quit` | Quit the running instance. |
| `--trigger <name>` | macOS-compatible alias: `area`, `window`, `display`, `clipboardOnly`, `text`. |

### Exit status

Capture commands wait until the capture is finished, then print the saved path (if any) on standard
output. That makes scripting straightforward:

```bash
file=$(screening --fullscreen --after nothing --no-shadow --output /tmp)
```

| Code | Meaning |
| --- | --- |
| 0 | Done, or cancelled by the user (nothing printed) |
| 1 | The capture failed (message on standard error) |
| 2 | Bad arguments |

## D-Bus API

Introspection XML: `/usr/share/dbus-1/interfaces/io.github.theroben.Screening.xml`. The service is
activatable, so calling it starts Screening if needed.

### Methods

| Method | Description |
| --- | --- |
| `CaptureRegion()` | Fire and forget, like the shortcut. |
| `CaptureFullscreen()` | Fire and forget. |
| `CaptureWindow()` | Fire and forget. |
| `CaptureText()` | Fire and forget. |
| `CaptureClipboardOnly()` | Fire and forget. |
| `Capture(s mode, a{sv} options) → s path` | Replies when finished with the saved path, or `""` when nothing was saved (cancelled, clipboard only, text). Fails with `io.github.theroben.Screening.Error.Failed`. |
| `OpenEditor(s path)` | Opens an image in the editor. |
| `ShowSettings()` | Opens Settings. |
| `SetActivationToken(s token)` | Hands over an xdg-activation token, so the next window can take focus on Wayland. |
| `Quit()` | Quits. |

`Capture` modes: `region`, `window`, `fullscreen`, `text`, `clipboard-only`. Options, all optional:

| Key | Type | Meaning |
| --- | --- | --- |
| `delay` | `i` | Seconds to wait first (0 to 600) |
| `clipboard-only` | `b` | Copy only, no file, no editor |
| `output` | `s` | PNG file or folder to save into |
| `after` | `s` | `editor`, `thumbnail` or `nothing` |
| `shadow` | `b` | Force the shadow on or off |
| `activation-token` | `s` | xdg-activation token for the editor window |

### Signals and properties

| Name | Kind | Description |
| --- | --- | --- |
| `CaptureSaved(s path)` | signal | A capture was written to disk. |
| `CaptureCopied()` | signal | A capture (or recognized text) went to the clipboard. |
| `CaptureFailed(s message)` | signal | A capture failed. |
| `Version` | `s` property | For example `1.1.2`. |
| `Backend` | `s` property | `KWin ScreenShot2`, `xdg-desktop-portal` or `X11`. |
| `Packaged` | `b` property | True when the package manager owns the install. |
| `Busy` | `b` property | True while a capture runs. |

### Examples

```bash
# Same as pressing Print
busctl --user call io.github.theroben.Screening /io/github/theroben/Screening \
    io.github.theroben.Screening CaptureRegion

# Full screen into a folder, no editor; prints the path
busctl --user call io.github.theroben.Screening /io/github/theroben/Screening \
    io.github.theroben.Screening Capture sa{sv} fullscreen 2 output s /tmp after s nothing

# React to saved screenshots, for example to sync or upload them
dbus-monitor --session "type='signal',interface='io.github.theroben.Screening',member='CaptureSaved'"
```

```python
# Python, with dbus-next or jeepney: the same calls work from any language with D-Bus bindings.
from jeepney import DBusAddress, new_method_call
from jeepney.io.blocking import open_dbus_connection
addr = DBusAddress('/io/github/theroben/Screening', bus_name='io.github.theroben.Screening',
                   interface='io.github.theroben.Screening')
conn = open_dbus_connection(bus='SESSION')
reply = conn.send_and_get_reply(new_method_call(addr, 'Capture', 'sa{sv}', ('region', {'after': ('s', 'nothing')})), timeout=3600)
print(reply.body[0])
```

## Capture backends

Screening picks the best route the session offers, in this order. `SCREENING_CAPTURE_BACKEND=kwin|grim|portal|x11`
forces one.

### KWin ScreenShot2 (Plasma)

Used on Plasma. It gives every screen at native resolution, KWin's own window picker, and no prompt.
KWin only serves apps whose **installed** desktop file names the interface:

```ini
X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2
```

KWin matches the calling process's executable (`/proc/<pid>/exe`) against the `Exec` line of installed
desktop files. So the binary must be `/usr/bin/screening` (or wherever `Exec=screening` resolves on
`PATH`), and it must not be wrapped in a script or interpreter. If KWin refuses (an uninstalled
development build), Screening switches to the portal for the rest of the session.

### grim (Hyprland, sway and other wlroots compositors)

Used on any Wayland session without KWin when [`grim`](https://gitlab.freedesktop.org/emersion/grim) is
installed, except GNOME (Mutter has no `wlr-screencopy`). It runs `grim -o <output>` for every screen at once,
so each screen comes at its own native resolution, with no prompt and **no xdg-desktop-portal needed**.
If grim can't capture (a compositor without screencopy, or Hyprland's permission system denying it),
Screening switches to the portal for the rest of the session.

Window capture on Hyprland freezes the screens, asks Hyprland over its IPC socket for the windows on the
shown workspaces (`j/clients`, `j/monitors`), and lets the user click one; a drag still draws an area. The
picture is cut from the frozen screen, with Hyprland's `decoration:rounding` as its corner radius. On other
wlroots compositors window capture is a drawn selection.

### xdg-desktop-portal

Used on other Wayland compositors, or on wlroots compositors without grim. Needs `xdg-desktop-portal` plus the desktop's backend
(`-kde`, `-gnome`, `-wlr`, `-hyprland`…). Region capture takes a screenshot of the whole desktop and
cuts it per screen. Window capture shows the portal's own picker. Some backends ask for permission the
first time.

### X11

`QScreen::grabWindow`. Window capture falls back to a drawn selection.

## Wayland behaviour that depends on the session

| Feature | How | Needs |
| --- | --- | --- |
| Selection overlay above panels | `wlr-layer-shell` overlay layer | `layer-shell-qt` (Plasma, wlroots compositors) |
| Pinned screenshots above windows | `wlr-layer-shell` top layer, moved with margins | `layer-shell-qt` |
| Glass toolbar showing a blurred desktop | KWin blur effect through `KWindowEffects` | `kwindowsystem`, Plasma's Blur effect on |
| Editor taking focus right after a shortcut | xdg-activation token from the launcher | `kwindowsystem` |
| Clipboard without keyboard focus | `ext-data-control` through `KSystemClipboard` | `kguiaddons` (falls back to `wl-copy`) |
| Thumbnail after capture | A notification with the `x-kde-urls` hint: Plasma shows a draggable preview | Any notification server; best on Plasma |
| Reduced motion | Plasma's animation speed set to Instant, or `SCREENING_REDUCE_MOTION=1` | |

## Settings

Users change settings in the Settings window, which writes `~/.config/screening/screening.conf`. For any
key that file doesn't set, Screening reads `/etc/xdg/screening/screening.conf` (the first match on
`$XDG_CONFIG_DIRS`), then its built-in default. Screening never writes the system file, so a distribution
can change defaults through package updates without touching user choices.

All keys, with built-in defaults (also installed as `/usr/share/screening/screening.conf.example`):

```ini
[General]
saveFolder=$PICTURES/Screenshots   # ~, $HOME and $PICTURES are expanded
afterCapture=editor                # editor | thumbnail | nothing
playAnimation=true
addShadow=true
captureSound=shutter               # shutter | liquid | scanner | instantCamera | none
clipboardOnlyMode=region           # region | window | fullscreen

[Appearance]
theme=liquid-glass                 # liquid-glass | dossier

[Updates]
checkAutomatically=true            # ignored for packaged installs
```

`dossier` is the dark look: near-black neutrals, square hairline frames with `+` crosshair corners
instead of glass and shadows, JetBrains Mono caps labels and one Signal red mark (`#E3263C`). Its fonts
are built into the binary, so nothing extra needs installing. A distribution whose own design language
this matches can ship `theme=dossier` in the system file; the Settings window still lets users switch.

`shutter` plays `camera-shutter` from the sound theme (`ocean` on Plasma, then `freedesktop`).

## Autostart

The package installs `/etc/xdg/autostart/io.github.theroben.Screening.desktop`, so Screening is in the
tray from login. The **Start at login** switch in Settings writes a `Hidden=true` override to
`~/.config/autostart/` (the same thing Plasma's Autostart settings do), and removes it when switched back
on. A distribution that wants it off by default can ship the override in `/etc/skel`.

Hyprland and other bare compositors don't read XDG autostart entries (unless started through UWSM). There,
Screening uses the systemd user unit `screening.service` (`WantedBy=graphical-session.target`) instead:
the **Start at login** switch runs `systemctl --user enable` / `disable` on it. Screening counts a desktop as
reading XDG autostart when `XDG_CURRENT_DESKTOP` names KDE, GNOME, Xfce, LXQt, MATE, Cinnamon and the like,
or when `xdg-desktop-autostart.target` is active. Current Hyprland starts `graphical-session.target` itself;
when a session doesn't, Settings shows the line to add to the compositor's startup instead.

## Hyprland

Install `grim` for capture; no portal is needed. A tray host (Waybar's `tray` module, or the shell's own
bar) shows the tray icon; without one Screening still runs and answers shortcuts. Bind the commands in
`hyprland.lua`:

```lua
hl.bind("Print", hl.dsp.exec_cmd("screening --region"))
hl.bind("SHIFT + Print", hl.dsp.exec_cmd("screening --fullscreen"))
hl.bind("SUPER + Print", hl.dsp.exec_cmd("screening --window"))
hl.bind("CTRL + Print", hl.dsp.exec_cmd("screening --clipboard-only"))
hl.bind("SUPER + SHIFT + T", hl.dsp.exec_cmd("screening --text"))
```

To start at login when the session has no `graphical-session.target`:

```lua
hl.on("hyprland.start", function() hl.exec_cmd("screening --tray") end)
```

With `ecosystem.enforce_permissions` on, allow grim to capture:
`hl.permission({ binary = "/usr/bin/grim", type = "screencopy", mode = "allow" })`.

## Updates

The built-in updater checks GitHub releases (tag `v<version>`) once a day and offers the release page.
It is **off** and hidden when either is true:

- `/usr/share/screening/packaged` exists. The PKGBUILD's `-DSCREENING_PACKAGED=ON` installs it.
- `SCREENING_PACKAGED=1` is set in the environment (`0` forces the updater on, for testing).

## Packaging (Arch)

`linux/packaging/arch/PKGBUILD` builds the tagged release. The first Linux release is tagged
`linux-v1.1.2`, since the macOS `v1.1.2` tag came before the port. From 1.1.3 on, one `v<version>` tag
covers both platforms.

```bash
cd linux/packaging/arch
updpkgsums      # after bumping pkgver for a new tag
makepkg -si
```

`PKGBUILD.local` builds from a checkout: `SCREENING_SOURCE=$PWD/../../.. makepkg -p PKGBUILD.local`.

Runtime dependencies: `qt6-base`, `qt6-multimedia`, `kwindowsystem`, `kguiaddons`, `layer-shell-qt`.
Optional: `grim` (Hyprland and wlroots capture), `tesseract` and a language pack, `xdg-desktop-portal-kde`, `wl-clipboard`,
`sound-theme-freedesktop`.

The build itself only requires Qt 6.4+. The three KDE libraries are optional at build time so the app
builds anywhere, and CMake prints which were found; the Arch package always has them.

## Environment variables

| Variable | Effect |
| --- | --- |
| `SCREENING_CAPTURE_BACKEND` | `kwin`, `grim`, `portal` or `x11` |
| `SCREENING_PACKAGED` | `1` turns the updater off, `0` turns it on |
| `SCREENING_REDUCE_MOTION` | `1` replaces the ripple with a soft flash |
| `SCREENING_NO_GL_ANIMATION` | Skip the OpenGL ripple (for broken drivers) |

## Privacy

Screenshots never leave the machine. Text recognition runs locally. The only network request is the
daily release check, which is off for packaged installs.
