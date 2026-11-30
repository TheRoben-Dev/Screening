#pragma once

#include <QColor>
#include <QPainter>
#include <QRectF>

/// Line icons drawn in code, so the toolbar looks the same under every icon theme.
enum class Icon { Select, Crop, Pen, Arrow, Box, Text, Step, Highlight, Blur, Undo, Redo, Shadow, Pin, Copy, Trash,
                  More, Less, Close, Check, Reset, Camera };

void paintIcon(QPainter &painter, Icon icon, const QRectF &box, const QColor &color);
QIcon makeIcon(Icon icon, const QColor &color, int size = 32);
