#include "CaptureFlash.h"

#include "app/Platform.h"
#include "editor/Glass.h"

#include <QDateTime>
#include <QFontMetricsF>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWindow>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QWidget>

namespace {

constexpr int kDurationMs = 1250;

const char *kVertex = R"(
attribute vec2 corner;
varying vec2 uv;
void main() {
    uv = corner;
    gl_Position = vec4(corner.x * 2.0 - 1.0, 1.0 - corner.y * 2.0, 0.0, 1.0);
}
)";

// Same model as the Metal shader on macOS: the screen is the surface of a liquid. The bending, the light
// and the shade all come from one height field's slope.
const char *kFragment = R"(
#ifdef GL_ES
precision highp float;
#endif
varying vec2 uv;
uniform sampler2D screen;
uniform vec4 rect;    // The capture, top-down, in logical pixels
uniform vec2 origin;  // Where the disturbance starts
uniform vec2 size;    // The screen, in logical pixels
uniform float radius;
uniform float time;

float roundedRectDistance(vec2 p, vec2 center, vec2 halfSize, float r) {
    vec2 q = abs(p - center) - halfSize + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

float surfaceHeight(vec2 p) {
    vec2 center = rect.xy + rect.zw * 0.5;
    vec2 halfSize = rect.zw * 0.5;
    float smallest = min(halfSize.x, halfSize.y);
    float corner = min(radius, smallest);
    float d = roundedRectDistance(p, center, halfSize, corner);
    float inner = min(roundedRectDistance(p, center, halfSize, max(corner, min(140.0, smallest))), 0.0);

    float t = time - length(p - origin) / 4200.0;
    if (t <= 0.0) return 0.0;

    vec2 fromCenter = p - center;
    float angle = atan(fromCenter.y, fromCenter.x);
    float along = (fromCenter.x + fromCenter.y) * 0.011;
    float wander = sin(angle * 3.0 + 1.3 + t * 3.0) + 0.6 * sin(angle * 7.0 - t * 5.0) + 0.8 * sin(along + t * 4.0);

    float height = 0.0;
    for (int i = 0; i < 2; i++) {
        float local = t - float(i) * 0.13;
        if (local <= 0.0) continue;
        float gain = i == 0 ? 1.0 : 0.42;
        float reach = 1.0 - exp(-local * 2.8);
        float life = smoothstep(0.0, 0.05, local) * exp(-local * 4.6) * gain;
        float width = 26.0 + local * 70.0;
        float x = (d - reach * 210.0 - wander * local * 14.0) / width;
        height += 8.0 * life * exp(-x * x) * cos(x * 2.0);
        float y = (inner + reach * 150.0 + wander * local * 10.0) / width;
        height += 6.0 * life * exp(-y * y) * cos(y * 2.0);
    }
    float press = exp(-t * 7.0) * smoothstep(0.0, 0.04, t);
    height -= 4.0 * press * smoothstep(0.0, -46.0, d);
    return height;
}

void main() {
    vec2 pos = uv * size;
    vec2 e = vec2(1.5, 0.0);
    vec2 slope = vec2(surfaceHeight(pos + e.xy) - surfaceHeight(pos - e.xy),
                      surfaceHeight(pos + e.yx) - surfaceHeight(pos - e.yx)) / (2.0 * e.x);
    float steepness = length(slope);
    float alpha = smoothstep(0.0015, 0.02, steepness);
    if (alpha <= 0.0) { gl_FragColor = vec4(0.0); return; }

    vec2 bend = -slope * 58.0;
    vec3 color = vec3(texture2D(screen, (pos + bend * 1.14) / size).r,
                      texture2D(screen, (pos + bend) / size).g,
                      texture2D(screen, (pos + bend * 0.86) / size).b);
    vec3 normal = normalize(vec3(-slope * 2.2, 1.0));
    vec3 light = normalize(vec3(-0.35, -0.75, 0.56));
    float shade = dot(normal, light) - light.z;
    color *= 1.0 + shade * 0.3;
    vec3 halfway = normalize(light + vec3(0.0, 0.0, 1.0));
    float glint = pow(max(dot(normal, halfway), 0.0), 90.0) * smoothstep(0.02, 0.2, steepness);
    color += vec3(0.94, 0.97, 1.0) * glint * 0.3;
    gl_FragColor = vec4(clamp(color, 0.0, 1.0) * alpha, alpha);
}
)";

class RippleWindow : public QOpenGLWindow, protected QOpenGLFunctions {
public:
    RippleWindow(const Screenshot &shot, QRectF rect, QPointF origin)
        : m_image(shot.backdrop.convertToFormat(QImage::Format_RGBA8888))
        , m_rect(rect)
        , m_origin(origin)
        , m_radius(shot.cornerRadius)
    {
        QSurfaceFormat format = QSurfaceFormat::defaultFormat();
        format.setAlphaBufferSize(8);
        setFormat(format);
        setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus);
        setScreen(shot.screen);
        setGeometry(shot.screen->geometry());
    }

    ~RippleWindow() override
    {
        if (context()) {
            makeCurrent();
            if (m_texture)
                glDeleteTextures(1, &m_texture);
            delete m_program;
            doneCurrent();
        }
    }

    bool failed() const { return m_failed; }

protected:
    void initializeGL() override
    {
        initializeOpenGLFunctions();
        m_program = new QOpenGLShaderProgram;
        if (!m_program->addShaderFromSourceCode(QOpenGLShader::Vertex, kVertex)
            || !m_program->addShaderFromSourceCode(QOpenGLShader::Fragment, kFragment)
            || !(m_program->bindAttributeLocation("corner", 0), m_program->link())) {
            qWarning("Screening: capture animation shader failed: %s", qPrintable(m_program->log()));
            m_failed = true;
            return;
        }
        glGenTextures(1, &m_texture);
        glBindTexture(GL_TEXTURE_2D, m_texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        // Rows go up top-down, so v = 0 is the top of the screen, matching the shader's coordinates.
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, m_image.width(), m_image.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, m_image.constBits());
        m_image = QImage(); // The GPU has it now.
    }

    void paintGL() override
    {
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        if (m_failed)
            return;
        if (!m_clock.isValid())
            m_clock.start(); // The clock starts on the first frame the user can actually see.
        static const GLfloat corners[] = {0, 0, 1, 0, 0, 1, 1, 1};
        m_program->bind();
        m_program->setUniformValue("screen", 0);
        m_program->setUniformValue("rect", QVector4D(m_rect.x(), m_rect.y(), m_rect.width(), m_rect.height()));
        m_program->setUniformValue("origin", QVector2D(m_origin));
        m_program->setUniformValue("size", QVector2D(width(), height()));
        m_program->setUniformValue("radius", GLfloat(m_radius));
        m_program->setUniformValue("time", GLfloat(m_clock.elapsed() / 1000.0));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_texture);
        m_program->enableAttributeArray(0);
        m_program->setAttributeArray(0, GL_FLOAT, corners, 2);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        m_program->disableAttributeArray(0);
        m_program->release();
        update(); // Next frame, in step with the display.
    }

private:
    QImage m_image;
    QRectF m_rect;
    QPointF m_origin;
    qreal m_radius;
    QOpenGLShaderProgram *m_program = nullptr;
    GLuint m_texture = 0;
    QElapsedTimer m_clock;
    bool m_failed = false;
};

/// No moving waves, just a brief soft brightening of the capture.
class SoftFlash : public QWidget {
public:
    SoftFlash(const Screenshot &shot)
        : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput
                               | Qt::WindowDoesNotAcceptFocus | Qt::Tool)
        , m_rect(shot.screenRect)
        , m_radius(shot.cornerRadius)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        if (!Platform::makeLayerSurface(this, shot.screen, Platform::Layer::Overlay, Platform::Keyboard::None, true))
            setGeometry(shot.screen->geometry());
        m_opacity = 0.22;
        auto *timer = new QTimer(this);
        timer->setInterval(16);
        m_clock.start();
        connect(timer, &QTimer::timeout, this, [this] {
            m_opacity = 0.22 * std::max(0.0, 1.0 - m_clock.elapsed() / 450.0);
            update();
        });
        timer->start();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        path.addRoundedRect(QRectF(m_rect), m_radius, m_radius);
        p.fillPath(path, QColor(255, 255, 255, int(255 * m_opacity)));
    }

private:
    QRect m_rect;
    qreal m_radius;
    qreal m_opacity;
    QElapsedTimer m_clock;
};

/// Nightgrid's confirmation: the capture turns to a dot matrix. A band of square dots, each sized by the
/// brightness under it, sweeps out from the centre in 24 fps steps and leaves the screen as it was;
/// the centre dot is the one Signal-red mark. A hairline frame with crosshair corners holds the capture,
/// and a slip logs what was taken and when. With reduced motion, only the frame and slip show.
class NightgridStamp : public QWidget {
public:
    NightgridStamp(const Screenshot &shot)
        : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput
                               | Qt::WindowDoesNotAcceptFocus | Qt::Tool)
        , m_rect(shot.screenRect)
        , m_pixels(QSize(qRound(shot.screenRect.width() * shot.scale), qRound(shot.screenRect.height() * shot.scale)))
        , m_time(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")))
        , m_animates(!Platform::reducesMotion())
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        if (!Platform::makeLayerSurface(this, shot.screen, Platform::Layer::Overlay, Platform::Keyboard::None, true))
            setGeometry(shot.screen->geometry());
        if (m_animates)
            sampleDots(shot);
        m_clock.start();
        auto *timer = new QTimer(this);
        timer->setInterval(1000 / kFps);
        connect(timer, &QTimer::timeout, this, [this, timer] {
            update();
            if (m_clock.elapsed() > kSweepEndMs + 100)
                timer->stop(); // Nothing moves after the sweep.
        });
        timer->start();
    }

protected:
    static constexpr int kFps = 24;
    static constexpr qreal kCell = 9;          // Logical pixels per dot
    static constexpr int kInMs = 380;          // The leading edge reaches the farthest corner
    static constexpr int kOutStartMs = 140;    // The trailing edge sets off
    static constexpr int kSweepEndMs = 600;    // and reaches the farthest corner

    /// Brightness per cell, from the frozen screen under the capture.
    void sampleDots(const Screenshot &shot)
    {
        m_cols = std::max(1, int(std::ceil(m_rect.width() / kCell)));
        m_rows = std::max(1, int(std::ceil(m_rect.height() / kCell)));
        if (shot.backdrop.isNull())
            return;
        const qreal s = shot.scale;
        const QRect source = QRectF(m_rect.x() * s, m_rect.y() * s, m_rect.width() * s, m_rect.height() * s)
                                 .toAlignedRect().intersected(shot.backdrop.rect());
        const QImage small = shot.backdrop.copy(source)
                                 .scaled(m_cols, m_rows, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                                 .convertToFormat(QImage::Format_Grayscale8);
        m_luma.resize(m_cols * m_rows);
        for (int y = 0; y < small.height() && y < m_rows; ++y) {
            const uchar *line = small.constScanLine(y);
            for (int x = 0; x < small.width() && x < m_cols; ++x)
                m_luma[y * m_cols + x] = line[x] / 255.0f;
        }
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, false);
        // Time moves in whole frames, so the sweep steps rather than glides.
        const qreal frameMs = 1000.0 / kFps;
        const qreal t = std::floor(m_clock.elapsed() / frameMs) * frameMs;

        if (m_animates && !m_luma.isEmpty() && t < kSweepEndMs)
            paintDots(p, t);

        p.setPen(QPen(Nightgrid::paper(), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(m_rect.adjusted(0, 0, -1, -1));
        Nightgrid::crosshairs(p, QRectF(m_rect), 8, 5, Nightgrid::paper());
        if (!m_animates || t >= kSweepEndMs - 120)
            paintSlip(p);
    }

    void paintDots(QPainter &p, qreal t)
    {
        const QPointF origin = QRectF(m_rect).center();
        const qreal far = std::hypot(m_rect.width() / 2.0, m_rect.height() / 2.0) + kCell;
        const qreal lead = std::min(1.0, t / kInMs) * far;
        const qreal trail = std::clamp((t - kOutStartMs) / (kSweepEndMs - kOutStartMs), 0.0, 1.0) * far;
        QColor ground = Nightgrid::ink0();
        ground.setAlphaF(0.88);
        const int originCol = std::clamp(int((origin.x() - m_rect.x()) / kCell), 0, m_cols - 1);
        const int originRow = std::clamp(int((origin.y() - m_rect.y()) / kCell), 0, m_rows - 1);
        p.save();
        p.setClipRect(m_rect);
        for (int row = 0; row < m_rows; ++row) {
            for (int col = 0; col < m_cols; ++col) {
                const QRectF cell(m_rect.x() + col * kCell, m_rect.y() + row * kCell, kCell, kCell);
                const qreal d = std::hypot(cell.center().x() - origin.x(), cell.center().y() - origin.y());
                if (d > lead || d <= trail)
                    continue;
                p.fillRect(cell, ground);
                // The leading edge is the beam: full dots. Behind it, dots take the brightness of the screen.
                const bool edge = lead - d < kCell * 2.2 && lead < far;
                const qreal level = edge ? 1.0 : 0.18 + 0.72 * m_luma[row * m_cols + col];
                const qreal size = std::max(1.0, std::round((kCell - 2) * level));
                const QRectF dot(cell.center() - QPointF(size / 2, size / 2), QSizeF(size, size));
                p.fillRect(dot.toAlignedRect(), Nightgrid::paper());
            }
        }
        // Where the sweep started stays marked in red until it ends: "now", in the sheet's terms.
        const QRectF start(m_rect.x() + originCol * kCell, m_rect.y() + originRow * kCell, kCell, kCell);
        p.fillRect(start, ground);
        p.fillRect(start.adjusted(1, 1, -1, -1).toAlignedRect(), Nightgrid::signal());
        p.restore();
    }

    void paintSlip(QPainter &p)
    {
        const QString size = QStringLiteral("%1 × %2").arg(m_pixels.width()).arg(m_pixels.height());
        const QFont strong = Nightgrid::mono(11, true), plain = Nightgrid::mono(11);
        const QString captured = tr("Captured");
        const qreal w1 = QFontMetricsF(strong).horizontalAdvance(captured.toUpper());
        const qreal w2 = QFontMetricsF(plain).horizontalAdvance(size);
        const qreal w3 = QFontMetricsF(plain).horizontalAdvance(m_time);
        QRectF slip(0, 0, std::ceil(10 + 6 + 10 + w1 + 12 + w2 + 12 + w3 + 10), 26);
        qreal y = m_rect.bottom() + 17;
        if (y + slip.height() > height() - 8)
            y = std::max<qreal>(m_rect.bottom() - slip.height() - 12, 8);
        slip.moveTopLeft(QPointF(std::clamp<qreal>(m_rect.left(), 8, width() - slip.width() - 8), y));
        Nightgrid::panel(p, slip, 1.0);
        qreal x = slip.left() + 10;
        p.fillRect(QRectF(x, slip.center().y() - 3, 6, 6), Nightgrid::signal());
        x += 16;
        p.setFont(strong);
        p.setPen(Nightgrid::paper());
        p.drawText(QRectF(x, slip.top(), w1 + 2, slip.height()), Qt::AlignVCenter | Qt::AlignLeft, captured);
        x += w1 + 12;
        p.setFont(plain);
        p.setPen(Nightgrid::paper2());
        p.drawText(QRectF(x, slip.top(), w2 + 2, slip.height()), Qt::AlignVCenter | Qt::AlignLeft, size);
        x += w2 + 12;
        p.drawText(QRectF(x, slip.top(), w3 + 2, slip.height()), Qt::AlignVCenter | Qt::AlignLeft, m_time);
    }

private:
    QRect m_rect;
    QSize m_pixels;
    QString m_time;
    bool m_animates;
    QElapsedTimer m_clock;
    int m_cols = 0, m_rows = 0;
    QList<float> m_luma;
};

QPointer<QObject> g_current;

}

namespace CaptureFlash {

void cancel()
{
    if (g_current) {
        if (auto *window = qobject_cast<QWindow *>(g_current.data()))
            window->destroy();
        g_current->deleteLater();
    }
    g_current = nullptr;
}

void play(const Screenshot &shot)
{
    cancel();
    if (!shot.screen || shot.backdrop.isNull() || shot.screenRect.isEmpty())
        return;
    QObject *flash = nullptr;
    if (Nightgrid::active()) {
        auto *widget = new NightgridStamp(shot);
        widget->show();
        flash = widget;
    } else if (!Platform::reducesMotion() && !qEnvironmentVariableIsSet("SCREENING_NO_GL_ANIMATION")) {
        // On a fresh capture the pointer was where the user acted; the selection's centre is the best
        // stand-in Wayland lets us know.
        const QPointF origin = QRectF(shot.screenRect).center();
        auto *window = new RippleWindow(shot, QRectF(shot.screenRect), origin);
        if (!Platform::makeLayerWindow(window, shot.screen, Platform::Layer::Overlay, Platform::Keyboard::None, true))
            window->setGeometry(shot.screen->geometry());
        window->show();
        flash = window;
    } else {
        auto *widget = new SoftFlash(shot);
        widget->show();
        flash = widget;
    }
    g_current = flash;
    QTimer::singleShot(kDurationMs, flash, [flash] {
        if (g_current == flash)
            cancel();
    });
}

}
