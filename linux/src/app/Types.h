#pragma once

#include <QImage>
#include <QPointer>
#include <QRect>
#include <QScreen>
#include <QString>

/// What a capture is asked to take.
enum class CaptureMode { Area, Window, Display };

/// The user-facing actions, one per shortcut and menu item.
enum class CaptureAction { Area, Window, Display, ClipboardOnly, Text };

enum class AfterCapture { Editor, Thumbnail, Nothing };

/// The app's look. Liquid Glass is the default; Nightgrid is the dark dossier look.
enum class Theme { LiquidGlass, Nightgrid };

QString toString(CaptureAction action);
bool captureActionFromString(const QString &name, CaptureAction *out);
QString toString(CaptureMode mode);
bool captureModeFromString(const QString &name, CaptureMode *out);
QString toString(AfterCapture after);
bool afterCaptureFromString(const QString &name, AfterCapture *out);
QString menuTitle(CaptureAction action);

/// A finished capture, in native pixels.
struct Screenshot {
    QImage image;
    /// Device pixels per logical pixel on the screen it came from.
    qreal scale = 1.0;
    QPointer<QScreen> screen;
    /// Where it was on that screen, in logical pixels. Empty when unknown (a picked window).
    QRect screenRect;
    /// The whole frozen screen, for the capture animation. Null when there is none.
    QImage backdrop;
    qreal cornerRadius = 0;
};
