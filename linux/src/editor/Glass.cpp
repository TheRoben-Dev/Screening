#include "Glass.h"

#include <QLinearGradient>
#include <QPainter>
#include <QWidget>

namespace Glass {

bool isDark(const QWidget *widget)
{
    const QColor window = widget ? widget->palette().color(QPalette::Window) : QColor(Qt::white);
    return window.lightnessF() < 0.5;
}

QColor foreground(bool dark) { return dark ? QColor(255, 255, 255, 235) : QColor(20, 20, 24, 225); }

QColor accent() { return QColor(0x0A, 0x84, 0xFF); }

void paint(QPainter &p, const QPainterPath &shape, bool dark, bool blurred, bool raised)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = shape.boundingRect();

    if (raised) {
        // A soft contact shadow, so the glass lifts off whatever is behind it.
        for (int i = 1; i <= 4; ++i) {
            QPainterPath s = shape.translated(0, i * 0.8);
            p.setPen(QPen(QColor(0, 0, 0, 14), i * 1.6));
            p.setBrush(Qt::NoBrush);
            p.drawPath(s);
        }
    }

    // Body: tinted, translucent, a touch lighter at the top like light caught in the material.
    QLinearGradient body(r.topLeft(), r.bottomLeft());
    if (dark) {
        body.setColorAt(0, QColor(58, 58, 66, blurred ? 120 : 228));
        body.setColorAt(1, QColor(30, 30, 36, blurred ? 140 : 236));
    } else {
        body.setColorAt(0, QColor(255, 255, 255, blurred ? 150 : 236));
        body.setColorAt(1, QColor(238, 238, 244, blurred ? 130 : 230));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(body);
    p.drawPath(shape);

    // Rim light: bright along the top edge, fading out, with a faint edge all round.
    QLinearGradient rim(r.topLeft(), r.bottomLeft());
    rim.setColorAt(0, QColor(255, 255, 255, dark ? 110 : 230));
    rim.setColorAt(0.5, QColor(255, 255, 255, dark ? 18 : 60));
    rim.setColorAt(1, QColor(255, 255, 255, dark ? 40 : 120));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QBrush(rim), 1.0));
    p.drawPath(shape);
    p.restore();
}

}

#include "app/Settings.h"

#include <QFont>
#include <QFontDatabase>

namespace Nightgrid {

bool active() { return Settings::instance().theme() == Theme::Nightgrid; }

void loadFonts()
{
    for (const char *name : {"JetBrainsMono-Regular", "JetBrainsMono-Medium", "InstrumentSerif-Regular",
                             "InstrumentSerif-Italic"})
        QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/%1.ttf").arg(QLatin1String(name)));
}

QColor ink0() { return QColor(0x05, 0x05, 0x06); }
QColor ink2() { return QColor(0x13, 0x13, 0x16); }
QColor rule() { return QColor(0x3A, 0x3A, 0x40); }
QColor paper3() { return QColor(0x5E, 0x5C, 0x58); }
QColor paper2() { return QColor(0x9A, 0x98, 0x93); }
QColor paper() { return QColor(0xEC, 0xEA, 0xE5); }
QColor signal() { return QColor(0xE3, 0x26, 0x3C); }

QFont mono(int pixelSize, bool medium, bool caps)
{
    QFont font(QStringLiteral("JetBrains Mono"));
    font.setStyleHint(QFont::Monospace);
    font.setPixelSize(pixelSize);
    font.setWeight(medium ? QFont::Medium : QFont::Normal);
    if (caps) {
        font.setCapitalization(QFont::AllUppercase);
        font.setLetterSpacing(QFont::AbsoluteSpacing, pixelSize * 0.2);
    }
    return font;
}

void panel(QPainter &p, const QRectF &rect, qreal opacity)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    QColor fill = ink0();
    fill.setAlphaF(opacity);
    const QRect r = rect.toAlignedRect();
    p.fillRect(r, fill);
    p.setPen(QPen(rule(), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(r.adjusted(0, 0, -1, -1));
    p.restore();
}

void crosshairs(QPainter &p, const QRectF &rect, qreal outset, qreal arm, const QColor &color)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QPen(color, 1));
    const QRectF r = rect.adjusted(-outset, -outset, outset, outset);
    for (const QPointF &c : {r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight()}) {
        p.drawLine(QPointF(c.x() - arm, c.y()), QPointF(c.x() + arm, c.y()));
        p.drawLine(QPointF(c.x(), c.y() - arm), QPointF(c.x(), c.y() + arm));
    }
    p.restore();
}

}
