#pragma once

#include <QImage>
#include <QMarginsF>

namespace Shadow {
/// Canvas added around the image, in logical pixels. More below, since the shadow falls downward.
QMarginsF margins();
/// The screenshot on a transparent canvas with a soft drop shadow, at the given device pixel ratio.
QImage apply(const QImage &image, qreal scale);
/// Gaussian-like blur of an alpha mask (three box passes). Exposed for tests.
void blurAlpha(QImage &alpha8, int radius);
}
