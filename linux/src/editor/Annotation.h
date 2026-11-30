#pragma once

#include <QColor>
#include <QImage>
#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QUuid>
#include <functional>
#include <optional>

enum class AnnotationColor { Red, Yellow, Green, Blue, Black, White };
QColor colorValue(AnnotationColor color);
QList<AnnotationColor> allAnnotationColors();

/// All geometry is in image pixels with a top-left origin.
struct Annotation {
    enum class Kind { Arrow, Box, Highlight, Blur, Text, Pen, Step };

    QUuid id = QUuid::createUuid();
    Kind kind = Kind::Box;
    AnnotationColor color = AnnotationColor::Red;
    qreal lineWidth = 8;

    QPointF from, to;        // Arrow
    QRectF rect;             // Box, Highlight, Blur
    QPointF origin;          // Text: top-left
    QString text;            // Text
    qreal fontSize = 44;     // Text
    QList<QPointF> points;   // Pen
    QPointF center;          // Step
    int number = 1;          // Step
    qreal diameter = 60;     // Step

    static Annotation arrow(QPointF from, QPointF to, AnnotationColor color, qreal width);
    static Annotation shape(Kind kind, QRectF rect, AnnotationColor color, qreal width);
    static Annotation textAt(QPointF origin, const QString &text, qreal fontSize, AnnotationColor color);
    static Annotation pen(const QList<QPointF> &points, AnnotationColor color, qreal width);
    static Annotation step(QPointF center, int number, qreal diameter, AnnotationColor color);

    QRectF bounds() const;
    bool hitTest(QPointF point, qreal tolerance) const;
    void move(QPointF delta);
    bool operator==(const Annotation &other) const;
};

/// One drawing path for the canvas and the export, so what you see is what gets saved.
namespace EditorRenderer {
/// Draws in image pixels. The painter's transform maps them to wherever they go.
void draw(QPainter &painter, const QList<Annotation> &annotations, const std::function<const QImage &()> &blurred);
void draw(QPainter &painter, const Annotation &annotation, const std::function<const QImage &()> &blurred);
QFont textFont(qreal fontSize);
QSizeF textSize(const QString &text, qreal fontSize);
/// A tapered shaft into a solid head.
QPainterPath arrowPath(QPointF from, QPointF to, qreal width);
/// Curves through the midpoints, which smooths the jitter of a hand-drawn line.
QPainterPath penPath(const QList<QPointF> &points);
/// Pixelates before smoothing, so the original text can't be recovered from the blur.
QImage makeBlurred(const QImage &image);
QImage exportImage(const QImage &base, const std::function<const QImage &()> &blurred,
                   const QList<Annotation> &annotations, std::optional<QRectF> crop);
}
