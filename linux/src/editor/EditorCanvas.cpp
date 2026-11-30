#include "EditorCanvas.h"

#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QWindow>
#include <QtMath>

namespace {
constexpr qreal kMargin = 24;
constexpr qreal kResizeBorder = 7;
}

EditorCanvas::EditorCanvas(EditorModel *model, QWidget *parent)
    : QWidget(parent)
    , m_model(model)
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_TranslucentBackground);
    connect(model, &EditorModel::changed, this, [this] {
        update();
        emit geometryChanged();
    });
    connect(model, &EditorModel::toolChanged, this, [this] {
        finishTextEditing();
        updateCursor(mapFromGlobal(QCursor::pos()));
    });
}

void EditorCanvas::setBottomInset(int inset)
{
    m_bottomInset = inset;
    update();
    emit geometryChanged();
}

void EditorCanvas::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    emit geometryChanged();
}

// MARK: Geometry

EditorCanvas::Layout EditorCanvas::layout() const
{
    Layout l;
    const QRectF display = m_model->displayRect();
    const qreal s = m_model->imageScale();
    QSizeF content = display.size() / s; // Logical size at 100 %
    QMarginsF shadow;
    if (m_model->previewsShadow()) {
        const QSize backdrop = const_cast<EditorModel *>(m_model)->shadowBackdrop().size();
        const QSizeF extra = QSizeF(backdrop) / s - content;
        // The shadow canvas adds the same margins as Shadow::margins(), in logical pixels.
        shadow = QMarginsF(extra.width() / 2, 44, extra.width() / 2, extra.height() - 44);
        content += QSizeF(shadow.left() + shadow.right(), shadow.top() + shadow.bottom());
    }
    const QRectF available = QRectF(rect()).adjusted(kMargin, kMargin, -kMargin, -kMargin - m_bottomInset);
    qreal fit = 1;
    if (content.width() > 0 && content.height() > 0)
        fit = std::min({1.0, available.width() / content.width(), available.height() / content.height()});
    fit = std::max(fit, 0.05);
    const QSizeF shown = content * fit;
    l.content = QRectF(available.center().x() - shown.width() / 2, available.center().y() - shown.height() / 2,
                       shown.width(), shown.height());
    l.image = l.content.marginsRemoved(shadow * fit);
    l.viewScale = fit / s;
    return l;
}

QRectF EditorCanvas::imageRect() const { return layout().image; }
QRectF EditorCanvas::contentRect() const { return layout().content; }

QPointF EditorCanvas::toImage(QPointF w) const
{
    const Layout l = layout();
    return m_model->displayRect().topLeft() + (w - l.image.topLeft()) / l.viewScale;
}

QPointF EditorCanvas::toWidget(QPointF i) const
{
    const Layout l = layout();
    return l.image.topLeft() + (i - m_model->displayRect().topLeft()) * l.viewScale;
}

Qt::Edges EditorCanvas::resizeEdges(QPointF pos) const
{
    Qt::Edges edges;
    if (pos.x() < kResizeBorder) edges |= Qt::LeftEdge;
    if (pos.x() > width() - kResizeBorder) edges |= Qt::RightEdge;
    if (pos.y() < kResizeBorder) edges |= Qt::TopEdge;
    if (pos.y() > height() - kResizeBorder) edges |= Qt::BottomEdge;
    return edges;
}

void EditorCanvas::updateCursor(QPointF pos)
{
    const Qt::Edges edges = resizeEdges(pos);
    if (edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge)) { setCursor(Qt::SizeFDiagCursor); return; }
    if (edges == (Qt::RightEdge | Qt::TopEdge) || edges == (Qt::LeftEdge | Qt::BottomEdge)) { setCursor(Qt::SizeBDiagCursor); return; }
    if (edges & (Qt::LeftEdge | Qt::RightEdge)) { setCursor(Qt::SizeHorCursor); return; }
    if (edges & (Qt::TopEdge | Qt::BottomEdge)) { setCursor(Qt::SizeVerCursor); return; }

    const bool overImage = imageRect().contains(pos);
    if (!overImage) {
        setCursor(Qt::ArrowCursor);
        return;
    }
    switch (m_model->tool()) {
    case EditorTool::Select:
        setCursor(m_model->topAnnotation(toImage(pos), 6 / layout().viewScale) ? Qt::OpenHandCursor : Qt::ArrowCursor);
        break;
    case EditorTool::Text: setCursor(Qt::IBeamCursor); break;
    case EditorTool::Step: setCursor(Qt::PointingHandCursor); break;
    default: setCursor(Qt::CrossCursor); break;
    }
}

// MARK: Painting

void EditorCanvas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    // The window has no background, so start from clear: otherwise pixels from an earlier layout
    // (a crop, the shadow, a wider toolbar) stay behind on a translucent window.
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.fillRect(rect(), Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const Layout l = layout();
    const QImage &base = m_model->base();

    if (m_model->previewsShadow()) {
        p.drawImage(l.content, m_model->shadowBackdrop());
    } else {
        const QRectF display = m_model->displayRect();
        p.drawImage(l.image, base, display);
    }

    // Annotations, in image pixels, clipped to what's shown.
    p.save();
    p.setClipRect(l.image);
    p.translate(l.image.topLeft());
    p.scale(l.viewScale, l.viewScale);
    p.translate(-m_model->displayRect().topLeft());
    auto blurred = [this]() -> const QImage & { return m_model->blurredImage(); };
    for (const Annotation &a : m_model->annotations())
        if (a.id != m_model->editingTextId())
            EditorRenderer::draw(p, a, blurred);
    if (auto draft = m_model->draft())
        EditorRenderer::draw(p, *draft, blurred);
    p.restore();

    // Selection outline.
    if (!m_model->selectedId().isNull()) {
        for (const Annotation &a : m_model->annotations()) {
            if (a.id != m_model->selectedId())
                continue;
            const QRectF b = QRectF(toWidget(a.bounds().topLeft()), toWidget(a.bounds().bottomRight())).adjusted(-5, -5, 5, 5);
            p.setPen(QPen(QColor(255, 255, 255, 220), 2.5));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(b, 5, 5);
            QPen dash(QColor(0x0A, 0x84, 0xFF), 1.5, Qt::DashLine);
            p.setPen(dash);
            p.drawRoundedRect(b, 5, 5);
        }
    }

    // Crop: the image in full, the area outside the crop dimmed, and corner handles.
    if (m_model->tool() == EditorTool::Crop) {
        const QRectF cropImage = m_model->draftCrop().value_or(m_model->fullRect());
        const QRectF crop(toWidget(cropImage.topLeft()), toWidget(cropImage.bottomRight()));
        QPainterPath outside;
        outside.addRect(l.image);
        QPainterPath inside;
        inside.addRect(crop);
        p.fillPath(outside.subtracted(inside), QColor(0, 0, 0, 130));
        p.setPen(QPen(Qt::white, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawRect(crop);
        // Rule-of-thirds guides.
        p.setPen(QPen(QColor(255, 255, 255, 80), 1));
        for (int i = 1; i < 3; ++i) {
            p.drawLine(QPointF(crop.left() + crop.width() * i / 3, crop.top()), QPointF(crop.left() + crop.width() * i / 3, crop.bottom()));
            p.drawLine(QPointF(crop.left(), crop.top() + crop.height() * i / 3), QPointF(crop.right(), crop.top() + crop.height() * i / 3));
        }
        p.setPen(QPen(Qt::white, 4, Qt::SolidLine, Qt::SquareCap));
        const qreal arm = std::min<qreal>(18, std::min(crop.width(), crop.height()) / 2);
        for (const QPointF corner : {crop.topLeft(), crop.topRight(), crop.bottomLeft(), crop.bottomRight()}) {
            const qreal dx = corner.x() == crop.left() ? arm : -arm;
            const qreal dy = corner.y() == crop.top() ? arm : -arm;
            p.drawLine(corner, corner + QPointF(dx, 0));
            p.drawLine(corner, corner + QPointF(0, dy));
        }
    }
}

// MARK: Mouse

std::optional<QRectF> EditorCanvas::cropHandleAnchor(QPointF imagePoint) const
{
    const auto crop = m_model->draftCrop();
    if (!crop)
        return std::nullopt;
    const qreal reach = 14 / layout().viewScale;
    const QPointF corners[] = {crop->topLeft(), crop->topRight(), crop->bottomLeft(), crop->bottomRight()};
    const QPointF opposite[] = {crop->bottomRight(), crop->bottomLeft(), crop->topRight(), crop->topLeft()};
    for (int i = 0; i < 4; ++i)
        if (QLineF(corners[i], imagePoint).length() <= reach)
            return QRectF(opposite[i], QSizeF(0, 0));
    return std::nullopt;
}

void EditorCanvas::mousePressEvent(QMouseEvent *event)
{
    setFocus();
    const QPointF pos = event->position();
    if (m_textField) {
        finishTextEditing();
        if (m_model->tool() == EditorTool::Text)
            return; // That click closed the field; the next one starts a new text.
    }
    if (event->button() != Qt::LeftButton)
        return;

    if (const Qt::Edges edges = resizeEdges(pos)) {
        if (QWindow *w = window()->windowHandle())
            w->startSystemResize(edges);
        return;
    }
    const Layout l = layout();
    const bool overImage = l.image.contains(pos);
    if (!overImage) {
        // No title bar, so the empty space around the image moves the window.
        if (QWindow *w = window()->windowHandle())
            w->startSystemMove();
        return;
    }

    const QPointF point = toImage(pos);
    m_dragStart = m_lastPoint = point;
    const AnnotationColor color = m_model->color();
    switch (m_model->tool()) {
    case EditorTool::Select: {
        if (auto hit = m_model->topAnnotation(point, 6 / l.viewScale)) {
            m_model->setSelectedId(hit->id);
            m_drag = Drag::Moving;
            m_movePushedUndo = false;
            setCursor(Qt::ClosedHandCursor);
        } else {
            m_model->setSelectedId(QUuid());
        }
        break;
    }
    case EditorTool::Crop: {
        const auto crop = m_model->draftCrop();
        if (auto anchor = cropHandleAnchor(point)) {
            m_drag = Drag::CropResize;
            m_cropAnchor = anchor->topLeft();
        } else if (crop && crop->contains(point)) {
            m_drag = Drag::CropMove;
            m_cropOriginal = *crop;
        } else {
            m_drag = Drag::CropNew;
        }
        break;
    }
    case EditorTool::Pen:
        m_model->setDraft(Annotation::pen({point}, color, m_model->lineWidth()));
        m_drag = Drag::Drawing;
        break;
    case EditorTool::Arrow:
        m_model->setDraft(Annotation::arrow(point, point, color, m_model->lineWidth()));
        m_drag = Drag::Drawing;
        break;
    case EditorTool::Box:
        m_model->setDraft(Annotation::shape(Annotation::Kind::Box, QRectF(point, point), color, m_model->lineWidth()));
        m_drag = Drag::Drawing;
        break;
    case EditorTool::Highlight:
        m_model->setDraft(Annotation::shape(Annotation::Kind::Highlight, QRectF(point, point), color, m_model->lineWidth()));
        m_drag = Drag::Drawing;
        break;
    case EditorTool::Blur:
        m_model->setDraft(Annotation::shape(Annotation::Kind::Blur, QRectF(point, point), color, m_model->lineWidth()));
        m_drag = Drag::Drawing;
        break;
    case EditorTool::Text: {
        std::optional<Annotation> existing;
        if (auto hit = m_model->topAnnotation(point, 4 / l.viewScale); hit && hit->kind == Annotation::Kind::Text)
            existing = hit;
        beginTextEditing(point, existing);
        break;
    }
    case EditorTool::Step:
        m_model->addStep(point);
        break;
    }
}

void EditorCanvas::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF pos = event->position();
    if (m_drag == Drag::None) {
        updateCursor(pos);
        return;
    }
    const QRectF full = m_model->fullRect();
    QPointF point = toImage(pos);
    const bool shift = event->modifiers() & Qt::ShiftModifier;

    switch (m_drag) {
    case Drag::None: break;
    case Drag::Moving: {
        if (!m_movePushedUndo) {
            m_model->pushUndo();
            m_movePushedUndo = true;
        }
        m_model->moveAnnotation(m_model->selectedId(), point - m_lastPoint);
        m_lastPoint = point;
        break;
    }
    case Drag::Drawing: {
        auto draft = m_model->draft();
        if (!draft)
            break;
        if (draft->kind == Annotation::Kind::Pen) {
            if (QLineF(draft->points.last(), point).length() >= 1.5 / layout().viewScale)
                draft->points.append(point);
        } else if (draft->kind == Annotation::Kind::Arrow) {
            if (shift) {
                // Snap to 45° steps.
                const QLineF line(m_dragStart, point);
                const qreal angle = qRound(line.angle() / 45.0) * 45.0;
                QLineF snapped = QLineF::fromPolar(line.length(), angle).translated(m_dragStart);
                point = snapped.p2();
            }
            draft->to = point;
        } else {
            QRectF r = QRectF(m_dragStart, point).normalized();
            if (shift && draft->kind == Annotation::Kind::Box) {
                const qreal side = std::max(r.width(), r.height());
                r = QRectF(m_dragStart, QSizeF(point.x() < m_dragStart.x() ? -side : side, point.y() < m_dragStart.y() ? -side : side)).normalized();
            }
            draft->rect = r;
        }
        m_model->setDraft(draft);
        break;
    }
    case Drag::CropNew:
        m_model->setDraftCrop(QRectF(m_dragStart, point).normalized().intersected(full));
        break;
    case Drag::CropResize:
        m_model->setDraftCrop(QRectF(m_cropAnchor, point).normalized().intersected(full));
        break;
    case Drag::CropMove: {
        QRectF moved = m_cropOriginal.translated(point - m_dragStart);
        moved.moveLeft(std::clamp(moved.left(), full.left(), full.right() - moved.width()));
        moved.moveTop(std::clamp(moved.top(), full.top(), full.bottom() - moved.height()));
        m_model->setDraftCrop(moved);
        break;
    }
    }
}

void EditorCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    const Drag drag = m_drag;
    m_drag = Drag::None;
    if (drag == Drag::Drawing) {
        if (auto draft = m_model->draft()) {
            m_model->setDraft(std::nullopt);
            const qreal minimum = 3 / layout().viewScale;
            bool keep = true;
            if (draft->kind == Annotation::Kind::Arrow)
                keep = QLineF(draft->from, draft->to).length() >= minimum * 2;
            else if (draft->kind != Annotation::Kind::Pen)
                keep = draft->rect.width() >= minimum && draft->rect.height() >= minimum;
            if (keep)
                m_model->add(*draft);
        }
    } else if (drag == Drag::CropNew) {
        const auto crop = m_model->draftCrop();
        if (crop && (crop->width() < 2 || crop->height() < 2))
            m_model->setDraftCrop(std::nullopt);
    }
    updateCursor(event->position());
}

void EditorCanvas::mouseDoubleClickEvent(QMouseEvent *event)
{
    // Double-clicking text with the select tool edits it.
    if (m_model->tool() != EditorTool::Select)
        return QWidget::mouseDoubleClickEvent(event);
    const QPointF point = toImage(event->position());
    if (auto hit = m_model->topAnnotation(point, 4 / layout().viewScale); hit && hit->kind == Annotation::Kind::Text) {
        m_drag = Drag::None;
        beginTextEditing(point, hit);
    }
}

// MARK: Text

void EditorCanvas::beginTextEditing(QPointF imagePoint, const std::optional<Annotation> &existing)
{
    finishTextEditing();
    m_replacingText = existing;
    m_textOrigin = existing ? existing->origin : imagePoint - QPointF(0, m_model->fontSize() * 0.6);
    m_textFontSize = existing ? existing->fontSize : m_model->fontSize();
    m_textColor = existing ? existing->color : m_model->color();
    if (existing)
        m_model->setEditingTextId(existing->id);

    m_textField = new QLineEdit(this);
    m_textField->setFrame(false);
    m_textField->setAttribute(Qt::WA_TranslucentBackground);
    QFont font = EditorRenderer::textFont(m_textFontSize * layout().viewScale);
    m_textField->setFont(font);
    const QColor color = colorValue(m_textColor);
    m_textField->setStyleSheet(QStringLiteral("QLineEdit { background: transparent; color: %1; padding: 0; margin: 0; }").arg(color.name()));
    m_textField->setTextMargins(0, 0, 0, 0);
    m_textField->setText(existing ? existing->text : QString());
    m_textField->installEventFilter(this);
    const QPointF at = toWidget(m_textOrigin);
    const int fieldHeight = QFontMetrics(font).height() + 4;
    m_textField->setGeometry(int(at.x()), int(at.y()), std::max(160, int(imageRect().right() - at.x())), fieldHeight);
    connect(m_textField, &QLineEdit::returnPressed, this, &EditorCanvas::finishTextEditing);
    m_textField->show();
    m_textField->setFocus();
    m_model->setDraft(std::nullopt);
}

void EditorCanvas::finishTextEditing()
{
    if (!m_textField)
        return;
    QLineEdit *field = m_textField;
    m_textField = nullptr;
    const QString text = field->text();
    field->hide();
    field->deleteLater();
    m_model->setEditingTextId(QUuid());
    if (m_replacingText) {
        Annotation updated = *m_replacingText;
        if (text.trimmed().isEmpty()) {
            m_model->setSelectedId(updated.id);
            m_model->deleteSelection();
        } else {
            updated.text = text;
            m_model->replace(updated);
        }
    } else if (!text.trimmed().isEmpty()) {
        m_model->add(Annotation::textAt(m_textOrigin, text, m_textFontSize, m_textColor));
    }
    m_replacingText.reset();
    setFocus();
}

void EditorCanvas::cancelTextEditing()
{
    if (!m_textField)
        return;
    m_textField->hide();
    m_textField->deleteLater();
    m_textField = nullptr;
    m_model->setEditingTextId(QUuid());
    m_replacingText.reset();
    setFocus();
}

bool EditorCanvas::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_textField && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape) {
            cancelTextEditing();
            return true;
        }
    }
    if (watched == m_textField && event->type() == QEvent::FocusOut) {
        // Clicking a toolbar button or elsewhere keeps what was typed.
        QMetaObject::invokeMethod(this, &EditorCanvas::finishTextEditing, Qt::QueuedConnection);
    }
    return QWidget::eventFilter(watched, event);
}

// MARK: Keys

void EditorCanvas::keyPressEvent(QKeyEvent *event)
{
    const Qt::KeyboardModifiers mods = event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier);
    const bool ctrl = mods & Qt::ControlModifier;
    const int key = event->key();

    if (key == Qt::Key_Escape) {
        if (m_model->tool() == EditorTool::Crop && m_model->draftCrop() != m_model->crop()) {
            m_model->cancelCrop();
            return;
        }
        emit escapePressed();
        return;
    }
    if (ctrl) {
        switch (key) {
        case Qt::Key_Z:
            if (mods & Qt::ShiftModifier) m_model->redo(); else m_model->undo();
            return;
        case Qt::Key_Y: m_model->redo(); return;
        case Qt::Key_C: emit copyRequested(); return;
        case Qt::Key_P: emit pinRequested(); return;
        case Qt::Key_S:
        case Qt::Key_Return:
        case Qt::Key_Enter: emit saveRequested(); return;
        case Qt::Key_W:
        case Qt::Key_Q: emit closeRequested(); return;
        default: break;
        }
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        if (m_model->tool() == EditorTool::Crop)
            m_model->applyCrop();
        return;
    }
    if (key == Qt::Key_Delete || key == Qt::Key_Backspace) {
        m_model->deleteSelection();
        return;
    }
    if (mods == Qt::NoModifier || mods == Qt::ShiftModifier) {
        const QString text = event->text().toLower();
        if (text.size() == 1) {
            if (text == u"s") {
                m_model->toggleShadow();
                return;
            }
            for (const ToolInfo &info : allTools()) {
                if (info.shortcut == text.at(0)) {
                    m_model->choose(info.tool);
                    return;
                }
            }
        }
    }
    QWidget::keyPressEvent(event);
}
