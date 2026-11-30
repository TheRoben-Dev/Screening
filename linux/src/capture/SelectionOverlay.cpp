#include "SelectionOverlay.h"

#include "app/Platform.h"

#include <QConicalGradient>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QWindow>
#include <QtMath>

void SelectionOverlay::run(const QList<FrozenScreen> &screens, const SelectionSession::Callback &callback)
{
    new SelectionSession(screens, callback);
}

SelectionSession::SelectionSession(const QList<FrozenScreen> &screens, Callback callback)
    : m_callback(std::move(callback))
{
    for (int i = 0; i < screens.size(); ++i) {
        if (!screens[i].screen)
            continue;
        auto *overlay = new SelectionOverlay(this, i, screens[i]);
        m_overlays << overlay;
    }
    if (m_overlays.isEmpty()) {
        QMetaObject::invokeMethod(this, [this] { finish(std::nullopt); }, Qt::QueuedConnection);
        return;
    }
    for (SelectionOverlay *overlay : std::as_const(m_overlays))
        overlay->show();
    // Keyboard goes to the screen under the pointer, so Esc works at once.
    QScreen *pointer = QGuiApplication::screenAt(QCursor::pos());
    for (SelectionOverlay *overlay : std::as_const(m_overlays)) {
        if (overlay->screen() == pointer) {
            Platform::activate(overlay);
            overlay->setFocus();
        }
    }
}

void SelectionSession::finish(std::optional<Result> result)
{
    if (m_finished)
        return;
    m_finished = true;
    for (SelectionOverlay *overlay : std::as_const(m_overlays)) {
        overlay->hide();
        overlay->deleteLater();
    }
    m_overlays.clear();
    // Let the compositor take the overlays down before anything captures or animates.
    QTimer::singleShot(40, this, [this, result] {
        m_callback(result);
        deleteLater();
    });
}

void SelectionSession::clearSelections(SelectionOverlay *keeper)
{
    for (SelectionOverlay *overlay : std::as_const(m_overlays))
        if (overlay != keeper)
            overlay->clearSelection();
}

SelectionOverlay::SelectionOverlay(SelectionSession *session, int index, const FrozenScreen &frozen)
    : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::BypassWindowManagerHint)
    , m_session(session)
    , m_index(index)
    , m_image(frozen.image)
{
    setAttribute(Qt::WA_DeleteOnClose, false);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setCursor(Qt::CrossCursor);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setWindowTitle(tr("Screening Selection"));
    m_image.setDevicePixelRatio(frozen.scale);

    if (!Platform::makeLayerSurface(this, frozen.screen, Platform::Layer::Overlay, Platform::Keyboard::Exclusive, true)) {
        if (QGuiApplication::platformName() != u"wayland")
            setWindowFlag(Qt::BypassWindowManagerHint, true);
        setGeometry(frozen.screen->geometry());
        setWindowState(Qt::WindowFullScreen);
        winId();
        if (windowHandle())
            windowHandle()->setScreen(frozen.screen);
    }

    m_animation.setInterval(16);
    connect(&m_animation, &QTimer::timeout, this, qOverload<>(&QWidget::update));
}

void SelectionOverlay::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_clock.start();
    if (!Platform::reducesMotion())
        m_animation.start();
}

QRect SelectionOverlay::selection() const
{
    if (!m_hasSelection)
        return {};
    return QRectF(m_start, m_current).normalized().toRect().intersected(rect());
}

void SelectionOverlay::clearSelection()
{
    m_hasSelection = false;
    m_dragging = false;
    update();
}

void SelectionOverlay::setSelection(const QRect &r)
{
    m_start = r.topLeft();
    m_current = r.bottomRight() + QPoint(1, 1);
    m_hasSelection = true;
    update();
}

void SelectionOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(rect(), m_image);

    const QRect sel = selection();
    const qreal radius = sel.isEmpty() ? 0 : std::min<qreal>(12, std::min(sel.width(), sel.height()) / 2.0);
    QPainterPath hole;
    hole.addRoundedRect(QRectF(sel), radius, radius);

    // The screen recedes behind the selection.
    QPainterPath dim;
    dim.addRect(QRectF(rect()));
    if (!sel.isEmpty())
        dim = dim.subtracted(hole);
    p.fillPath(dim, QColor(0, 0, 0, sel.isEmpty() ? 70 : 110));

    if (sel.isEmpty()) {
        // A gentle hint, centred near the top, until the first drag.
        const QString hint = tr("Drag to capture  ·  Esc to cancel");
        QFont font = p.font();
        font.setPixelSize(15);
        font.setWeight(QFont::Medium);
        p.setFont(font);
        const QRectF text = p.fontMetrics().boundingRect(hint).adjusted(-18, -10, 18, 10);
        const QRectF pill(QPointF((width() - text.width()) / 2, 48), text.size());
        p.setPen(QPen(QColor(255, 255, 255, 60), 1));
        p.setBrush(QColor(20, 20, 24, 170));
        p.drawRoundedRect(pill, pill.height() / 2, pill.height() / 2);
        p.setPen(QColor(255, 255, 255, 230));
        p.drawText(pill, Qt::AlignCenter, hint);
        return;
    }

    // A wide faint band of light that spills both ways across the edge.
    for (int i = 6; i >= 1; --i) {
        p.setPen(QPen(QColor(255, 255, 255, 10 + (6 - i) * 6), i * 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(hole);
    }
    p.setPen(QPen(QColor(255, 255, 255, 210), 1.5));
    p.drawPath(hole);

    // Two bright arcs, opposite each other, with long soft tails, running around the edge.
    if (!Platform::reducesMotion()) {
        const qreal angle = std::fmod(m_clock.elapsed() / 1000.0 * 70.0, 360.0);
        QConicalGradient shimmer(QRectF(sel).center(), angle);
        const QColor bright(255, 255, 255, 255), clear(255, 255, 255, 0);
        shimmer.setColorAt(0.0, bright);
        shimmer.setColorAt(0.12, clear);
        shimmer.setColorAt(0.38, clear);
        shimmer.setColorAt(0.5, bright);
        shimmer.setColorAt(0.62, clear);
        shimmer.setColorAt(0.88, clear);
        shimmer.setColorAt(1.0, bright);
        p.setPen(QPen(QBrush(shimmer), 3.0));
        p.drawPath(hole);
    }

    // Size badge, in the pixels the file will have.
    const qreal scale = m_image.devicePixelRatio();
    const QString size = QStringLiteral("%1 × %2").arg(qRound(sel.width() * scale)).arg(qRound(sel.height() * scale));
    QFont font = p.font();
    font.setPixelSize(12);
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    QRectF badge = p.fontMetrics().boundingRect(size).adjusted(-10, -5, 10, 5);
    QPointF at(sel.center().x() - badge.width() / 2, sel.bottom() + 12);
    if (at.y() + badge.height() > height() - 8)
        at.setY(sel.bottom() - badge.height() - 12);
    at.setX(std::clamp<qreal>(at.x(), 8, width() - badge.width() - 8));
    badge.moveTopLeft(at);
    p.setPen(QPen(QColor(255, 255, 255, 50), 1));
    p.setBrush(QColor(20, 20, 24, 190));
    p.drawRoundedRect(badge, badge.height() / 2, badge.height() / 2);
    p.setPen(Qt::white);
    p.drawText(badge, Qt::AlignCenter, size);
}

void SelectionOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        m_session->finish(std::nullopt);
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;
    m_session->clearSelections(this);
    m_start = m_current = event->position();
    m_dragging = true;
    m_hasSelection = true;
    update();
}

void SelectionOverlay::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging)
        return;
    QPointF pos = event->position();
    pos.setX(std::clamp<qreal>(pos.x(), 0, width()));
    pos.setY(std::clamp<qreal>(pos.y(), 0, height()));
    m_current = pos;
    update();
}

void SelectionOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_dragging)
        return;
    m_dragging = false;
    const QRect sel = selection();
    // A stray click is not a selection: keep waiting for a real drag.
    if (sel.width() < 4 || sel.height() < 4) {
        clearSelection();
        return;
    }
    m_session->finish(Result{m_index, sel});
}

void SelectionOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        m_session->finish(std::nullopt);
        return;
    }
    // Enter takes the whole screen, a handy shortcut when the selection would be everything.
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        const QRect sel = selection();
        m_session->finish(Result{m_index, sel.isEmpty() ? rect() : sel});
        return;
    }
    QWidget::keyPressEvent(event);
}
