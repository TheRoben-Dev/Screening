#include "Floating.h"

#include "ImageOutput.h"
#include "Notifications.h"
#include "Platform.h"
#include "editor/Glass.h"
#include "editor/Icons.h"

#include <QContextMenuEvent>
#include <QCursor>
#include <QGuiApplication>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QWindow>

namespace {
constexpr int kPad = 14; // Room around the image for its shadow
}

void PinnedImage::pin(const QImage &image, qreal scale)
{
    auto *pinned = new PinnedImage(image, scale);
    pinned->show();
}

PinnedImage::PinnedImage(const QImage &image, qreal scale)
    : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
    , m_image(image)
    , m_scale(scale > 0 ? scale : 1)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setMouseTracking(true);
    setWindowTitle(tr("Pinned Screenshot"));
    m_image.setDevicePixelRatio(1);

    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect visible = screen->availableGeometry();
    const QSizeF natural = QSizeF(image.size()) / m_scale;
    m_zoom = std::min({1.0, visible.width() * 0.6 / natural.width(), visible.height() * 0.6 / natural.height()});
    const QSize size = (natural * m_zoom).toSize() + QSize(kPad * 2, kPad * 2);
    resize(size);
    m_margins = QMargins((visible.width() - size.width()) / 2, (visible.height() - size.height()) / 2, 0, 0);

    // On Wayland a layer surface is the only way to stay above other windows, and moving it is a
    // matter of changing its margins from the screen's corner.
    m_layer = Platform::makeLayerSurface(this, screen, Platform::Layer::Top, Platform::Keyboard::OnDemand, false,
                                         Qt::TopEdge | Qt::LeftEdge, m_margins);
    if (!m_layer)
        move(visible.topLeft() + QPoint(m_margins.left(), m_margins.top()));
}

QRectF PinnedImage::imageArea() const { return QRectF(rect()).adjusted(kPad, kPad, -kPad, -kPad); }

QRectF PinnedImage::closeButton() const { return QRectF(imageArea().topLeft() + QPointF(8, 8), QSizeF(24, 24)); }

void PinnedImage::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRectF area = imageArea();
    if (Nightgrid::active()) {
        // No shadow: a 1 px hairline and crosshairs in the margin the shadow used to fill.
        p.drawImage(area, m_image);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(QPen(Nightgrid::rule(), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(area.toAlignedRect().adjusted(0, 0, -1, -1));
        Nightgrid::crosshairs(p, area, 7, 4, Nightgrid::paper3());
        if (m_hover) {
            const QRect button = closeButton().toAlignedRect();
            p.fillRect(button, Nightgrid::ink0());
            p.drawRect(button.adjusted(0, 0, -1, -1));
            p.setRenderHint(QPainter::Antialiasing);
            paintIcon(p, Icon::Close, closeButton().adjusted(7, 7, -7, -7), Nightgrid::paper());
        }
        return;
    }
    for (int i = kPad; i > 0; i -= 2) {
        QPainterPath shadow;
        shadow.addRoundedRect(area.adjusted(-i, -i + 4, i, i + 4).intersected(QRectF(rect())), 8 + i, 8 + i);
        p.fillPath(shadow, QColor(0, 0, 0, 5));
    }
    QPainterPath clip;
    clip.addRoundedRect(area, 6, 6);
    p.setClipPath(clip);
    p.drawImage(area, m_image);
    p.setClipping(false);
    p.setPen(QPen(QColor(255, 255, 255, 40), 1));
    p.drawPath(clip);
    if (m_hover) {
        QPainterPath circle;
        circle.addEllipse(closeButton());
        Glass::paint(p, circle, true, false);
        paintIcon(p, Icon::Close, closeButton().adjusted(6, 6, -6, -6), Qt::white);
    }
}

void PinnedImage::enterEvent(QEnterEvent *)
{
    m_hover = true;
    update();
}

void PinnedImage::leaveEvent(QEvent *)
{
    m_hover = false;
    update();
}

void PinnedImage::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (closeButton().contains(event->position())) {
        close();
        return;
    }
    if (!m_layer) {
        if (windowHandle())
            windowHandle()->startSystemMove();
        return;
    }
    m_dragging = true;
    m_dragStart = event->globalPosition();
    m_dragMargins = m_margins;
}

void PinnedImage::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging)
        return;
    const QPointF delta = event->globalPosition() - m_dragStart;
    m_margins = QMargins(m_dragMargins.left() + int(delta.x()), m_dragMargins.top() + int(delta.y()), 0, 0);
    Platform::setLayerMargins(this, m_margins);
}

void PinnedImage::mouseReleaseEvent(QMouseEvent *) { m_dragging = false; }

void PinnedImage::wheelEvent(QWheelEvent *event)
{
    // Ctrl + scroll resizes the pin.
    if (!(event->modifiers() & Qt::ControlModifier))
        return;
    const qreal factor = event->angleDelta().y() > 0 ? 1.1 : 1 / 1.1;
    m_zoom = std::clamp(m_zoom * factor, 0.1, 4.0);
    resize((QSizeF(m_image.size()) / m_scale * m_zoom).toSize() + QSize(kPad * 2, kPad * 2));
    update();
}

void PinnedImage::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    menu.addAction(tr("Copy"), this, [this] { Clipboard::copy(m_image); });
    menu.addAction(tr("Unpin"), this, &QWidget::close);
    menu.exec(event->globalPos());
}

void PinnedImage::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape)
        close();
    else if (event->matches(QKeySequence::Copy))
        Clipboard::copy(m_image);
    else
        QWidget::keyPressEvent(event);
}

// MARK: Message

namespace {
class MessageBubble : public QWidget {
public:
    explicit MessageBubble(const QString &text)
        : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput
                               | Qt::WindowDoesNotAcceptFocus | Qt::ToolTip)
        , m_text(text)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_DeleteOnClose);
        m_nightgrid = Nightgrid::active();
        QFont f = font();
        f.setPixelSize(14);
        f.setWeight(QFont::Medium);
        setFont(m_nightgrid ? Nightgrid::mono(12, true) : f);
        const QSize text_ = fontMetrics().size(0, text);
        // Nightgrid: room for the red square and for crosshairs outside the slip.
        resize(text_.width() + (m_nightgrid ? 80 : 48), text_.height() + (m_nightgrid ? 44 : 32));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        if (m_nightgrid) {
            // A dossier slip: red square for "now", the message in mono caps, crosshairs on the corners.
            const QRectF slip = QRectF(rect()).adjusted(10, 10, -10, -10);
            Nightgrid::panel(p, slip, 1.0);
            Nightgrid::crosshairs(p, slip, 5, 4, Nightgrid::paper3());
            p.fillRect(QRectF(slip.left() + 16, slip.center().y() - 3, 6, 6), Nightgrid::signal());
            p.setPen(Nightgrid::paper());
            p.drawText(slip.adjusted(34, 0, -12, 0), Qt::AlignVCenter | Qt::AlignLeft, m_text);
            return;
        }
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath capsule;
        const QRectF r = QRectF(rect()).adjusted(4, 4, -4, -6);
        capsule.addRoundedRect(r, r.height() / 2, r.height() / 2);
        const bool dark = Glass::isDark(this);
        Glass::paint(p, capsule, dark, false);
        p.setPen(Glass::foreground(dark));
        p.drawText(r, Qt::AlignCenter, m_text);
    }

private:
    QString m_text;
    bool m_nightgrid = false;
};

QPointer<MessageBubble> g_bubble;
}

namespace GlassMessage {

void show(const QString &text)
{
    if (g_bubble)
        g_bubble->close();
    if (Platform::isWayland()) {
#ifndef HAVE_LAYERSHELLQT
        Notifications::instance().notify(text, QString(), QString(), {}, 2000);
        return;
#endif
    }
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    auto *bubble = new MessageBubble(text);
    if (!Platform::makeLayerSurface(bubble, screen, Platform::Layer::Overlay, Platform::Keyboard::None, false, Qt::BottomEdge,
                                    QMargins(0, 0, 0, 60))) {
        const QRect visible = screen->availableGeometry();
        bubble->move(visible.center().x() - bubble->width() / 2, visible.bottom() - 60 - bubble->height());
    }
    bubble->show();
    g_bubble = bubble;
    QTimer::singleShot(1600, bubble, &QWidget::close);
}

}
