#include "Annotation.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QtMath>

QColor colorValue(AnnotationColor color)
{
    // Close to the system accent palette, saturated enough to read on any screenshot.
    switch (color) {
    case AnnotationColor::Red: return QColor(0xFF, 0x38, 0x3C);
    case AnnotationColor::Yellow: return QColor(0xFF, 0xCC, 0x00);
    case AnnotationColor::Green: return QColor(0x30, 0xD1, 0x58);
    case AnnotationColor::Blue: return QColor(0x0A, 0x84, 0xFF);
    case AnnotationColor::Black: return QColor(Qt::black);
    case AnnotationColor::White: return QColor(Qt::white);
    }
    return Qt::red;
}

QList<AnnotationColor> allAnnotationColors()
{
    return {AnnotationColor::Red, AnnotationColor::Yellow, AnnotationColor::Green,
            AnnotationColor::Blue, AnnotationColor::Black, AnnotationColor::White};
}

Annotation Annotation::arrow(QPointF from, QPointF to, AnnotationColor color, qreal width)
{
    Annotation a;
    a.kind = Kind::Arrow;
    a.from = from;
    a.to = to;
    a.color = color;
    a.lineWidth = width;
    return a;
}

Annotation Annotation::shape(Kind kind, QRectF rect, AnnotationColor color, qreal width)
{
    Annotation a;
    a.kind = kind;
    a.rect = rect.normalized();
    a.color = color;
    a.lineWidth = width;
    return a;
}

Annotation Annotation::textAt(QPointF origin, const QString &text, qreal fontSize, AnnotationColor color)
{
    Annotation a;
    a.kind = Kind::Text;
    a.origin = origin;
    a.text = text;
    a.fontSize = fontSize;
    a.color = color;
    return a;
}

Annotation Annotation::pen(const QList<QPointF> &points, AnnotationColor color, qreal width)
{
    Annotation a;
    a.kind = Kind::Pen;
    a.points = points;
    a.color = color;
    a.lineWidth = width;
    return a;
}

Annotation Annotation::step(QPointF center, int number, qreal diameter, AnnotationColor color)
{
    Annotation a;
    a.kind = Kind::Step;
    a.center = center;
    a.number = number;
    a.diameter = diameter;
    a.color = color;
    return a;
}

static QRectF boundingBox(const QList<QPointF> &points)
{
    if (points.isEmpty())
        return {};
    qreal minX = points.first().x(), maxX = minX, minY = points.first().y(), maxY = minY;
    for (const QPointF &p : points) {
        minX = std::min(minX, p.x()); maxX = std::max(maxX, p.x());
        minY = std::min(minY, p.y()); maxY = std::max(maxY, p.y());
    }
    return QRectF(QPointF(minX, minY), QPointF(maxX, maxY));
}

static qreal distanceToSegment(QPointF p, QPointF a, QPointF b)
{
    const qreal dx = b.x() - a.x(), dy = b.y() - a.y();
    const qreal lengthSquared = dx * dx + dy * dy;
    if (lengthSquared <= 0)
        return std::hypot(p.x() - a.x(), p.y() - a.y());
    const qreal t = std::clamp(((p.x() - a.x()) * dx + (p.y() - a.y()) * dy) / lengthSquared, 0.0, 1.0);
    return std::hypot(p.x() - (a.x() + t * dx), p.y() - (a.y() + t * dy));
}

QRectF Annotation::bounds() const
{
    switch (kind) {
    case Kind::Arrow:
        return QRectF(from, to).normalized().adjusted(-lineWidth * 2, -lineWidth * 2, lineWidth * 2, lineWidth * 2);
    case Kind::Box:
    case Kind::Highlight:
    case Kind::Blur:
        return rect;
    case Kind::Text:
        return QRectF(origin, EditorRenderer::textSize(text, fontSize));
    case Kind::Pen:
        return boundingBox(points).adjusted(-lineWidth, -lineWidth, lineWidth, lineWidth);
    case Kind::Step:
        return QRectF(center.x() - diameter / 2, center.y() - diameter / 2, diameter, diameter);
    }
    return {};
}

bool Annotation::hitTest(QPointF point, qreal tolerance) const
{
    if (kind == Kind::Arrow)
        return distanceToSegment(point, from, to) <= std::max(lineWidth, tolerance);
    if (kind == Kind::Pen) {
        for (int i = 1; i < points.size(); ++i)
            if (distanceToSegment(point, points[i - 1], points[i]) <= std::max(lineWidth, tolerance))
                return true;
        return points.size() == 1 && QLineF(points.first(), point).length() <= std::max(lineWidth, tolerance);
    }
    return bounds().adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(point);
}

void Annotation::move(QPointF delta)
{
    from += delta;
    to += delta;
    rect.translate(delta);
    origin += delta;
    center += delta;
    for (QPointF &p : points)
        p += delta;
}

bool Annotation::operator==(const Annotation &o) const
{
    return id == o.id && kind == o.kind && color == o.color && lineWidth == o.lineWidth && from == o.from && to == o.to
        && rect == o.rect && origin == o.origin && text == o.text && fontSize == o.fontSize && points == o.points
        && center == o.center && number == o.number && diameter == o.diameter;
}

namespace EditorRenderer {

QFont textFont(qreal fontSize)
{
    QFont font;
    font.setPixelSize(std::max(1, qRound(fontSize)));
    font.setWeight(QFont::DemiBold);
    return font;
}

QSizeF textSize(const QString &text, qreal fontSize)
{
    QFontMetricsF metrics(textFont(fontSize));
    qreal width = 0;
    const QStringList lines = text.split(u'\n');
    for (const QString &line : lines)
        width = std::max(width, metrics.horizontalAdvance(line));
    return QSizeF(width, metrics.lineSpacing() * lines.size());
}

QPainterPath penPath(const QList<QPointF> &points)
{
    QPainterPath path;
    if (points.isEmpty())
        return path;
    path.moveTo(points.first());
    for (int i = 1; i < points.size(); ++i) {
        const QPointF control = points[i - 1], next = points[i];
        path.quadTo(control, (control + next) / 2);
    }
    path.lineTo(points.last());
    return path;
}

QPainterPath arrowPath(QPointF from, QPointF to, qreal width)
{
    QPainterPath path;
    const qreal dx = to.x() - from.x(), dy = to.y() - from.y();
    const qreal length = std::hypot(dx, dy);
    if (length < 1)
        return path;
    const QPointF unit(dx / length, dy / length);
    const QPointF normal(-unit.y(), unit.x());
    const qreal headLength = std::min(width * 4.5, length * 0.7);
    const qreal headHalf = headLength * 0.55;
    const QPointF neck = to - unit * headLength * 0.8;
    const QPointF headBase = to - unit * headLength;
    auto offset = [&](QPointF p, qreal amount) { return p + normal * amount; };

    path.moveTo(offset(from, width * 0.2));
    path.lineTo(offset(neck, width * 0.55));
    path.lineTo(offset(headBase, headHalf));
    path.lineTo(to);
    path.lineTo(offset(headBase, -headHalf));
    path.lineTo(offset(neck, -width * 0.55));
    path.lineTo(offset(from, -width * 0.2));
    path.closeSubpath();
    return path;
}

void draw(QPainter &p, const Annotation &a, const std::function<const QImage &()> &blurred)
{
    const QColor color = colorValue(a.color);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    switch (a.kind) {
    case Annotation::Kind::Arrow:
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPath(arrowPath(a.from, a.to, a.lineWidth));
        break;
    case Annotation::Kind::Box: {
        QPen pen(color, a.lineWidth);
        pen.setJoinStyle(Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        const qreal radius = a.lineWidth * 1.5;
        p.drawRoundedRect(a.rect, radius, radius);
        break;
    }
    case Annotation::Kind::Highlight: {
        QColor fill = color;
        fill.setAlphaF(0.4);
        p.fillRect(a.rect, fill);
        break;
    }
    case Annotation::Kind::Blur: {
        const QImage &image = blurred();
        const QRect clipped = a.rect.toAlignedRect().intersected(image.rect());
        if (!clipped.isEmpty())
            p.drawImage(clipped.topLeft(), image, clipped);
        break;
    }
    case Annotation::Kind::Text: {
        p.setFont(textFont(a.fontSize));
        p.setPen(color);
        const QSizeF size = textSize(a.text, a.fontSize);
        p.drawText(QRectF(a.origin, size), Qt::AlignLeft | Qt::AlignTop, a.text);
        break;
    }
    case Annotation::Kind::Pen: {
        QPen pen(color, a.lineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        if (a.points.size() == 1)
            p.drawPoint(a.points.first());
        else
            p.drawPath(penPath(a.points));
        break;
    }
    case Annotation::Kind::Step: {
        const QRectF circle(a.center.x() - a.diameter / 2, a.center.y() - a.diameter / 2, a.diameter, a.diameter);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(circle);
        const bool darkText = a.color == AnnotationColor::Yellow || a.color == AnnotationColor::White;
        QFont font;
        font.setPixelSize(std::max(1, qRound(a.diameter * 0.58)));
        font.setBold(true);
        p.setFont(font);
        p.setPen(darkText ? Qt::black : Qt::white);
        p.drawText(circle, Qt::AlignCenter, QString::number(a.number));
        break;
    }
    }
    p.restore();
}

void draw(QPainter &p, const QList<Annotation> &annotations, const std::function<const QImage &()> &blurred)
{
    for (const Annotation &a : annotations)
        draw(p, a, blurred);
}

QImage makeBlurred(const QImage &input)
{
    QImage image = input.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(1);
    const int block = std::max(16, std::min(image.width(), image.height()) / 60);
    // Averaging down to one pixel per block throws the detail away for good. Scaling back up
    // smoothly then turns the blocks into a soft blur instead of a mosaic.
    const QSize small(std::max(1, image.width() / block), std::max(1, image.height() / block));
    QImage reduced = image.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QImage out = reduced.scaled(image.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return out.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

QImage exportImage(const QImage &base, const std::function<const QImage &()> &blurred,
                   const QList<Annotation> &annotations, std::optional<QRectF> crop)
{
    const QRect full = base.rect();
    const QRect target = (crop ? crop->toAlignedRect() : full).intersected(full);
    if (target.isEmpty())
        return {};
    QImage out(target.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.translate(-target.topLeft());
    QImage plain = base;
    plain.setDevicePixelRatio(1);
    p.drawImage(0, 0, plain);
    draw(p, annotations, blurred);
    p.end();
    out.setDevicePixelRatio(base.devicePixelRatio());
    return out;
}

}
