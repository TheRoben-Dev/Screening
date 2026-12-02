#pragma once

#include <QColor>
#include <QPainterPath>

class QPainter;
class QWidget;

/// The glass look shared by the toolbar, popups, pins and messages. Where the compositor blurs the
/// window behind it (Plasma), the fill stays light and the desktop shows through; elsewhere it gets
/// more opaque so text stays readable.
namespace Glass {
bool isDark(const QWidget *widget);
void paint(QPainter &painter, const QPainterPath &shape, bool dark, bool blurred, bool raised = true);
QColor foreground(bool dark);
QColor accent();
}

class QFont;
class QRectF;

/// The Nightgrid look: near-black neutrals, square corners, 1 px hairline frames with + crosshair corners
/// in place of glass and shadows, mono caps labels, and Signal red for at most three marks in view.
namespace Nightgrid {
/// Whether the user (or the distribution's defaults) picked Nightgrid.
bool active();
/// Registers the bundled JetBrains Mono and Instrument Serif. Missing fonts fall back to the system's.
void loadFonts();

QColor ink0();   // #050506 ground
QColor ink2();   // #131316 raised, hovered
QColor rule();   // #3A3A40 frames, hairlines
QColor paper3(); // #5E5C58 labels
QColor paper2(); // #9A9893 secondary text
QColor paper();  // #ECEAE5 text, inverted active
QColor signal(); // #E3263C

/// JetBrains Mono at a pixel size, with .2em tracking when it's for caps labels.
QFont mono(int pixelSize, bool medium = false, bool caps = true);
/// A square Ink 0 panel with a 1 px Rule frame, kept on whole pixels.
void panel(QPainter &painter, const QRectF &rect, qreal opacity = 0.96);
/// + marks centred on the corners of `rect` grown by `outset`.
void crosshairs(QPainter &painter, const QRectF &rect, qreal outset, qreal arm, const QColor &color);
}
