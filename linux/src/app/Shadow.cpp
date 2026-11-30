#include "Shadow.h"

#include <QPainter>
#include <algorithm>
#include <cmath>
#include <vector>

namespace Shadow {

QMarginsF margins() { return QMarginsF(64, 44, 64, 88); }

namespace {
void boxPass(uchar *data, int length, int stride, int radius, std::vector<int> &line)
{
    // One running-sum box blur along a row or column.
    line.resize(length);
    for (int i = 0; i < length; ++i)
        line[i] = data[i * stride];
    const int window = radius * 2 + 1;
    int sum = 0;
    for (int i = -radius; i <= radius; ++i)
        sum += line[std::clamp(i, 0, length - 1)];
    for (int i = 0; i < length; ++i) {
        data[i * stride] = uchar(sum / window);
        sum += line[std::min(i + radius + 1, length - 1)] - line[std::max(i - radius, 0)];
    }
}
}

void blurAlpha(QImage &alpha, int radius)
{
    if (radius < 1 || alpha.isNull())
        return;
    Q_ASSERT(alpha.format() == QImage::Format_Alpha8);
    const int w = alpha.width(), h = alpha.height();
    std::vector<int> line;
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y)
            boxPass(alpha.scanLine(y), w, 1, radius, line);
        uchar *bits = alpha.bits();
        const int stride = int(alpha.bytesPerLine());
        for (int x = 0; x < w; ++x)
            boxPass(bits + x, h, stride, radius, line);
    }
}

namespace {
/// The image's silhouette, blurred, as a shadow of the given strength. Blurs at reduced size for speed.
QImage shadowLayer(const QImage &source, QSize canvas, QPointF offset, qreal blur, qreal opacity)
{
    const qreal sigma = std::max<qreal>(blur / 2.0, 0.5);
    const qreal reduce = std::clamp<qreal>(sigma / 6.0, 1.0, 8.0);
    const QSize small(std::max(1, int(std::ceil(canvas.width() / reduce))), std::max(1, int(std::ceil(canvas.height() / reduce))));

    QImage mask(small, QImage::Format_Alpha8);
    mask.fill(0);
    {
        QPainter p(&mask);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.scale(1 / reduce, 1 / reduce);
        p.drawImage(offset, source);
    }
    // Three box passes of radius r approximate a gaussian with sigma ≈ r.
    blurAlpha(mask, std::max(1, int(std::round(sigma / reduce))));

    QImage layer(canvas, QImage::Format_ARGB32_Premultiplied);
    layer.fill(Qt::transparent);
    QPainter p(&layer);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(QPointF(0, 0), QSizeF(canvas)), mask);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(layer.rect(), QColor(0, 0, 0, int(255 * opacity)));
    return layer;
}
}

QImage apply(const QImage &input, qreal scale)
{
    if (input.isNull())
        return input;
    QImage image = input.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(1);
    const QMarginsF m = margins();
    const QPointF origin(std::round(m.left() * scale), std::round(m.top() * scale));
    const QSize canvas(image.width() + int(origin.x() * 2), image.height() + int(origin.y() + std::round(m.bottom() * scale)));

    QImage out(canvas, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    // A wide soft shadow that falls downward, and a tight one that defines the edge.
    p.drawImage(0, 0, shadowLayer(image, canvas, origin + QPointF(0, 22 * scale), 56 * scale, 0.42));
    p.drawImage(0, 0, shadowLayer(image, canvas, origin, 3 * scale, 0.30));
    p.drawImage(origin, image);
    p.end();
    out.setDevicePixelRatio(input.devicePixelRatio());
    return out;
}

}
