#include "Icons.h"

#include <QIcon>
#include <QPainterPath>
#include <QPixmap>

void paintIcon(QPainter &p, Icon icon, const QRectF &box, const QColor &color)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    // Icons are designed on a 20 × 20 grid, centred in the box.
    const qreal unit = std::min(box.width(), box.height()) / 20.0;
    p.translate(box.center());
    p.scale(unit, unit);
    p.translate(-10, -10);
    QPen pen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    switch (icon) {
    case Icon::Select: {
        QPainterPath path;
        path.moveTo(5, 3);
        path.lineTo(5, 16);
        path.lineTo(8.5, 12.8);
        path.lineTo(11, 17.5);
        path.lineTo(13, 16.6);
        path.lineTo(10.6, 12);
        path.lineTo(15.5, 12);
        path.closeSubpath();
        p.setBrush(color);
        p.drawPath(path);
        break;
    }
    case Icon::Crop:
        p.drawPolyline(QPolygonF({{5, 1.5}, {5, 15}, {18.5, 15}}));
        p.drawPolyline(QPolygonF({{1.5, 5}, {15, 5}, {15, 18.5}}));
        break;
    case Icon::Pen: {
        QPainterPath path;
        path.moveTo(4, 17);
        path.lineTo(5, 12.5);
        path.lineTo(13.5, 4);
        path.lineTo(16, 6.5);
        path.lineTo(7.5, 15);
        path.closeSubpath();
        p.drawPath(path);
        p.drawLine(QPointF(11.5, 6), QPointF(14, 8.5));
        break;
    }
    case Icon::Arrow:
        p.drawLine(QPointF(4.5, 15.5), QPointF(15, 5));
        p.drawPolyline(QPolygonF({{8, 4.5}, {15.5, 4.5}, {15.5, 12}}));
        break;
    case Icon::Box:
        p.drawRoundedRect(QRectF(3, 5, 14, 10), 2.2, 2.2);
        break;
    case Icon::Text: {
        QFont font;
        font.setPixelSize(12);
        font.setWeight(QFont::DemiBold);
        p.setFont(font);
        p.drawText(QRectF(0, 0, 20, 20), Qt::AlignCenter, QStringLiteral("Aa"));
        break;
    }
    case Icon::Step: {
        p.drawEllipse(QRectF(3, 3, 14, 14));
        QFont font;
        font.setPixelSize(9);
        font.setBold(true);
        p.setFont(font);
        p.drawText(QRectF(3, 3, 14, 14), Qt::AlignCenter, QStringLiteral("1"));
        break;
    }
    case Icon::Highlight: {
        QPainterPath path;
        path.moveTo(6, 12);
        path.lineTo(13, 3.5);
        path.lineTo(16.5, 6.5);
        path.lineTo(9.5, 15);
        path.closeSubpath();
        p.drawPath(path);
        p.drawLine(QPointF(6, 12), QPointF(4.5, 15.5));
        p.drawLine(QPointF(4.5, 15.5), QPointF(9.5, 15));
        p.drawLine(QPointF(3, 18), QPointF(17, 18));
        break;
    }
    case Icon::Blur: {
        QPainterPath drop;
        drop.moveTo(10, 2.5);
        drop.cubicTo(10, 2.5, 4.5, 9, 4.5, 12.2);
        drop.cubicTo(4.5, 15.4, 7, 17.6, 10, 17.6);
        drop.cubicTo(13, 17.6, 15.5, 15.4, 15.5, 12.2);
        drop.cubicTo(15.5, 9, 10, 2.5, 10, 2.5);
        p.drawPath(drop);
        QPainterPath half = drop.intersected([] { QPainterPath r; r.addRect(10, 0, 10, 20); return r; }());
        p.setBrush(color);
        p.drawPath(half);
        break;
    }
    case Icon::Undo:
    case Icon::Redo: {
        if (icon == Icon::Redo) {
            p.translate(20, 0);
            p.scale(-1, 1);
        }
        QPainterPath path;
        path.moveTo(5, 8.5);
        path.lineTo(12, 8.5);
        path.cubicTo(15, 8.5, 16.5, 10.5, 16.5, 12.5);
        path.cubicTo(16.5, 14.5, 15, 16, 12, 16);
        path.lineTo(9, 16);
        p.drawPath(path);
        p.drawPolyline(QPolygonF({{8, 5}, {4.5, 8.5}, {8, 12}}));
        break;
    }
    case Icon::Shadow:
        p.setBrush(QColor(color.red(), color.green(), color.blue(), 90));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(6, 7, 11, 9), 2, 2);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(3, 4, 11, 9), 2, 2);
        break;
    case Icon::Pin: {
        QPainterPath head;
        head.moveTo(7, 3);
        head.lineTo(13, 3);
        head.lineTo(12, 8);
        head.lineTo(14.5, 11);
        head.lineTo(5.5, 11);
        head.lineTo(8, 8);
        head.closeSubpath();
        p.drawPath(head);
        p.drawLine(QPointF(10, 11), QPointF(10, 17.5));
        break;
    }
    case Icon::Copy:
        p.drawRoundedRect(QRectF(7, 6, 9.5, 11.5), 2, 2);
        p.drawPolyline(QPolygonF({{4, 13.5}, {4, 4.5}, {5.5, 3}, {12.5, 3}}));
        break;
    case Icon::Trash:
        p.drawLine(QPointF(3.5, 5.5), QPointF(16.5, 5.5));
        p.drawPolyline(QPolygonF({{7.5, 5.5}, {7.5, 3}, {12.5, 3}, {12.5, 5.5}}));
        p.drawPolyline(QPolygonF({{5, 5.5}, {6, 17}, {14, 17}, {15, 5.5}}));
        p.drawLine(QPointF(8.5, 8.5), QPointF(8.8, 14));
        p.drawLine(QPointF(11.5, 8.5), QPointF(11.2, 14));
        break;
    case Icon::More:
        p.drawPolyline(QPolygonF({{8, 4}, {14, 10}, {8, 16}}));
        break;
    case Icon::Less:
        p.drawPolyline(QPolygonF({{12, 4}, {6, 10}, {12, 16}}));
        break;
    case Icon::Close:
        p.drawLine(QPointF(5.5, 5.5), QPointF(14.5, 14.5));
        p.drawLine(QPointF(14.5, 5.5), QPointF(5.5, 14.5));
        break;
    case Icon::Check:
        p.drawPolyline(QPolygonF({{4, 10.5}, {8.5, 15}, {16, 5.5}}));
        break;
    case Icon::Reset: {
        QPainterPath arc;
        arc.arcMoveTo(QRectF(4, 4, 12, 12), 120);
        arc.arcTo(QRectF(4, 4, 12, 12), 120, 290);
        p.drawPath(arc);
        p.drawPolyline(QPolygonF({{4, 3.5}, {6.6, 5.8}, {3.8, 8}}));
        break;
    }
    case Icon::Camera: {
        // The tray icon: a viewfinder.
        const qreal c = 4.5;
        p.drawPolyline(QPolygonF({{2.5, 2.5 + c}, {2.5, 2.5}, {2.5 + c, 2.5}}));
        p.drawPolyline(QPolygonF({{17.5 - c, 2.5}, {17.5, 2.5}, {17.5, 2.5 + c}}));
        p.drawPolyline(QPolygonF({{17.5, 17.5 - c}, {17.5, 17.5}, {17.5 - c, 17.5}}));
        p.drawPolyline(QPolygonF({{2.5 + c, 17.5}, {2.5, 17.5}, {2.5, 17.5 - c}}));
        p.drawEllipse(QPointF(10, 10), 3.2, 3.2);
        break;
    }
    }
    p.restore();
}

QIcon makeIcon(Icon icon, const QColor &color, int size)
{
    QIcon result;
    for (int scale : {1, 2}) {
        QPixmap pixmap(size * scale, size * scale);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        paintIcon(p, icon, QRectF(0, 0, size * scale, size * scale), color);
        p.end();
        pixmap.setDevicePixelRatio(scale);
        result.addPixmap(pixmap);
    }
    return result;
}
