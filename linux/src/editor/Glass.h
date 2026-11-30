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
