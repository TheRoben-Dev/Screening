#include "SelectionOverlay.h"

#include "app/Platform.h"
#include "editor/Glass.h"

#include <QConicalGradient>
#include <QFontMetricsF>
#include <QRegion>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QWindow>
#include <QtMath>

void SelectionOverlay::run(const QList<FrozenScreen> &screens, bool pickWindows, const SelectionSession::Callback &callback)
{
    new SelectionSession(screens, pickWindows, callback);
}

SelectionSession::SelectionSession(const QList<FrozenScreen> &screens, bool pickWindows, Callback callback)
    : m_callback(std::move(callback))
{
    for (int i = 0; i < screens.size(); ++i) {
        if (!screens[i].screen)
            continue;
        auto *overlay = new SelectionOverlay(this, i, screens[i], pickWindows);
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

SelectionOverlay::SelectionOverlay(SelectionSession *session, int index, const FrozenScreen &frozen, bool pickWindows)
    : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::BypassWindowManagerHint)
    , m_session(session)
    , m_index(index)
    , m_image(frozen.image)
    , m_pickWindows(pickWindows)
    , m_windows(frozen.windows)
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
    if (m_pickWindows) {
        const QPoint pointer = mapFromGlobal(QCursor::pos());
        if (rect().contains(pointer))
            m_pointer = pointer;
    }
    // Dossier has nothing that moves on its own, so it needs no animation timer.
    if (!Platform::reducesMotion() && !Dossier::active())
        m_animation.start();
}

bool SelectionOverlay::dragIsArea() const
{
    if (!m_hasSelection)
        return false;
    const QRectF r = QRectF(m_start, m_current).normalized();
    return r.width() >= 4 && r.height() >= 4;
}

QRect SelectionOverlay::hoveredWindow() const
{
    if (!m_pickWindows || dragIsArea() || m_pointer.x() < 0)
        return {};
    for (const QRect &window : m_windows)
        if (window.contains(m_pointer.toPoint()))
            return window.intersected(rect());
    return {};
}

QRect SelectionOverlay::selection() const
{
    if (dragIsArea())
        return QRectF(m_start, m_current).normalized().toRect().intersected(rect());
    return hoveredWindow();
}

QString SelectionOverlay::hintText() const
{
    return m_pickWindows ? tr("Click a window or drag an area  ·  Esc to cancel") : tr("Drag to capture  ·  Esc to cancel");
}

void SelectionOverlay::clearSelection()
{
    m_hasSelection = false;
    m_dragging = false;
    m_pointer = QPointF(-1, -1); // The pointer is on another screen now.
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
    if (Dossier::active()) {
        paintDossier(p);
        return;
    }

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
        const QString hint = hintText();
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

/// A survey frame instead of the light show: Ink 0 dims the screen, a square 1 px Paper hairline with
/// crosshairs on its outer corners marks the selection, a red square marks the point being dragged,
/// and the size is a mono readout.
void SelectionOverlay::paintDossier(QPainter &p)
{
    p.setRenderHint(QPainter::Antialiasing, false);
    const QRect sel = selection();
    QColor dim = Dossier::ink0();
    dim.setAlphaF(0.55);
    QRegion shade(rect());
    if (!sel.isEmpty())
        shade -= QRegion(sel);
    for (const QRect &r : shade)
        p.fillRect(r, dim);

    if (sel.isEmpty()) {
        const QString hint = hintText();
        p.setFont(Dossier::mono(11, true));
        const QRectF text = p.fontMetrics().boundingRect(hint).adjusted(-16, -9, 16, 9);
        const QRectF slip(QPointF(std::round((width() - text.width()) / 2), 48), text.size());
        Dossier::panel(p, slip, 0.94);
        Dossier::crosshairs(p, slip, 5, 4, Dossier::paper3());
        p.setPen(Dossier::paper());
        p.drawText(slip, Qt::AlignCenter, hint);
        return;
    }

    p.setPen(QPen(Dossier::paper(), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(sel.adjusted(0, 0, -1, -1));
    Dossier::crosshairs(p, QRectF(sel), 7, 5, Dossier::paper());
    if (m_dragging)
        p.fillRect(QRectF(m_current - QPointF(2.5, 2.5), QSizeF(5, 5)), Dossier::signal());

    const qreal scale = m_image.devicePixelRatio();
    const QString label = dragIsArea() ? tr("Area") : tr("Window");
    const QString size = QStringLiteral("%1 × %2").arg(qRound(sel.width() * scale)).arg(qRound(sel.height() * scale));
    const QFont labelFont = Dossier::mono(10);
    const QFont valueFont = Dossier::mono(12, true, false);
    const qreal labelWidth = QFontMetricsF(labelFont).horizontalAdvance(label.toUpper());
    const qreal valueWidth = QFontMetricsF(valueFont).horizontalAdvance(size);
    QRectF badge(0, 0, std::ceil(labelWidth + valueWidth + 30), 26);
    QPointF at(std::round(sel.center().x() - badge.width() / 2), sel.bottom() + 16);
    if (at.y() + badge.height() > height() - 8)
        at.setY(sel.bottom() - badge.height() - 16);
    at.setX(std::clamp<qreal>(at.x(), 8, width() - badge.width() - 8));
    badge.moveTopLeft(at);
    Dossier::panel(p, badge, 0.94);
    p.setFont(labelFont);
    p.setPen(Dossier::paper3());
    p.drawText(badge.adjusted(10, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, label);
    p.setFont(valueFont);
    p.setPen(Dossier::paper());
    p.drawText(badge.adjusted(0, 0, -10, 0), Qt::AlignVCenter | Qt::AlignRight, size);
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
    m_pointer = event->position();
    m_start = m_current = event->position();
    m_dragging = true;
    m_hasSelection = true;
    update();
}

void SelectionOverlay::mouseMoveEvent(QMouseEvent *event)
{
    if (m_pickWindows) {
        const QRect before = hoveredWindow();
        m_pointer = event->position();
        if (!m_dragging && hoveredWindow() != before)
            update();
    }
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
    if (!dragIsArea()) {
        // A click: takes the window under it when picking windows. Otherwise a stray click is not a
        // selection, so keep waiting for a real drag.
        m_hasSelection = false;
        const QRect window = hoveredWindow();
        if (!window.isEmpty())
            m_session->finish(Result{m_index, window, true});
        else
            update();
        return;
    }
    m_session->finish(Result{m_index, selection(), false});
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
        m_session->finish(Result{m_index, sel.isEmpty() ? rect() : sel, !sel.isEmpty() && !dragIsArea()});
        return;
    }
    QWidget::keyPressEvent(event);
}

void SelectionOverlay::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    if (m_pickWindows && !m_dragging) {
        m_pointer = QPointF(-1, -1);
        update();
    }
}
