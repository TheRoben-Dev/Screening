#include "EditorModel.h"

#include "app/Shadow.h"

const QList<ToolInfo> &allTools()
{
    static const QList<ToolInfo> tools = {
        {EditorTool::Crop, QObject::tr("Crop"), u'c', true},
        {EditorTool::Pen, QObject::tr("Pen"), u'p', true},
        {EditorTool::Arrow, QObject::tr("Arrow"), u'a', true},
        {EditorTool::Box, QObject::tr("Rectangle"), u'r', true},
        {EditorTool::Text, QObject::tr("Text"), u't', true},
        {EditorTool::Select, QObject::tr("Select"), u'v', false},
        {EditorTool::Step, QObject::tr("Numbered Step"), u'n', false},
        {EditorTool::Highlight, QObject::tr("Highlight"), u'h', false},
        {EditorTool::Blur, QObject::tr("Blur"), u'b', false},
    };
    return tools;
}

const ToolInfo &toolInfo(EditorTool tool)
{
    for (const ToolInfo &info : allTools())
        if (info.tool == tool)
            return info;
    return allTools().first();
}

qreal strokePoints(StrokeSize size)
{
    switch (size) {
    case StrokeSize::Small: return 2.5;
    case StrokeSize::Medium: return 4;
    case StrokeSize::Large: return 7;
    }
    return 4;
}

qreal fontPoints(StrokeSize size)
{
    switch (size) {
    case StrokeSize::Small: return 15;
    case StrokeSize::Medium: return 22;
    case StrokeSize::Large: return 34;
    }
    return 22;
}

EditorModel::EditorModel(const QImage &image, qreal scale, bool showsShadow, QObject *parent)
    : QObject(parent)
    , m_base(image.convertToFormat(QImage::Format_ARGB32_Premultiplied))
    , m_scale(scale > 0 ? scale : 1)
    , m_showsShadow(showsShadow)
    , m_initialShadow(showsShadow)
{
    m_base.setDevicePixelRatio(1);
}

const QImage &EditorModel::blurredImage()
{
    if (m_blurred.isNull())
        m_blurred = EditorRenderer::makeBlurred(m_base);
    return m_blurred;
}

QRectF EditorModel::displayRect() const
{
    return m_tool == EditorTool::Crop ? fullRect() : m_crop.value_or(fullRect());
}

void EditorModel::setDraftCrop(std::optional<QRectF> rect)
{
    m_draftCrop = rect;
    emit changed();
}

void EditorModel::setDraft(std::optional<Annotation> draft)
{
    m_draft = draft;
    emit changed();
}

void EditorModel::toggleShadow()
{
    pushUndo();
    m_showsShadow = !m_showsShadow;
    emit changed();
}

const QImage &EditorModel::shadowBackdrop()
{
    if (!m_backdropValid || m_backdropCrop != m_crop) {
        QImage piece = m_crop ? m_base.copy(m_crop->toAlignedRect()) : m_base;
        m_backdrop = Shadow::apply(piece, m_scale);
        m_backdropCrop = m_crop;
        m_backdropValid = true;
    }
    return m_backdrop;
}

void EditorModel::setSelectedId(const QUuid &id)
{
    m_selectedId = id;
    // Show the selection's style, so the toolbar tells the truth about what's picked.
    for (const Annotation &a : m_annotations)
        if (a.id == id)
            m_penColor = a.color;
    emit changed();
}

void EditorModel::setEditingTextId(const QUuid &id)
{
    m_editingTextId = id;
    emit changed();
}

void EditorModel::choose(EditorTool tool)
{
    if (tool == m_tool)
        return;
    if (m_tool == EditorTool::Crop)
        commitDraftCrop();
    if (tool == EditorTool::Crop) {
        m_toolBeforeCrop = m_tool;
        m_draftCrop = m_crop;
    }
    if (tool != EditorTool::Select)
        m_selectedId = QUuid();
    if (!toolInfo(tool).everyday)
        m_showsAllTools = true; // Its key was pressed, so show where it went.
    m_tool = tool;
    emit toolChanged();
    emit changed();
}

void EditorModel::setShowsAllTools(bool shows)
{
    if (!shows && !toolInfo(m_tool).everyday)
        choose(EditorTool::Arrow);
    m_showsAllTools = shows;
    emit toolChanged();
    emit changed();
}

void EditorModel::applyCrop() { choose(m_toolBeforeCrop == EditorTool::Crop ? EditorTool::Select : m_toolBeforeCrop); }

void EditorModel::resetCrop() { setDraftCrop(std::nullopt); }

void EditorModel::cancelCrop()
{
    m_draftCrop = m_crop;
    applyCrop();
}

void EditorModel::commitDraftCrop()
{
    std::optional<QRectF> cleaned;
    if (m_draftCrop && m_draftCrop->width() >= 2 && m_draftCrop->height() >= 2)
        cleaned = QRectF(m_draftCrop->toAlignedRect()).intersected(fullRect());
    if (cleaned != m_crop) {
        pushUndo();
        m_crop = cleaned;
    }
    m_draftCrop.reset();
}

AnnotationColor EditorModel::color() const
{
    // The highlighter keeps its own color: nobody wants a red marker because the last arrow was red.
    return m_tool == EditorTool::Highlight ? m_markerColor : m_penColor;
}

void EditorModel::setColor(AnnotationColor color)
{
    if (m_tool == EditorTool::Highlight)
        m_markerColor = color;
    else
        m_penColor = color;
    applyStyleToSelection([color](Annotation &a) { a.color = color; });
    emit changed();
}

void EditorModel::setSize(StrokeSize size)
{
    m_size = size;
    const qreal width = lineWidth(), font = fontSize();
    applyStyleToSelection([width, font](Annotation &a) {
        a.lineWidth = width;
        if (a.kind == Annotation::Kind::Text)
            a.fontSize = font;
    });
    emit changed();
}

void EditorModel::applyStyleToSelection(const std::function<void(Annotation &)> &change)
{
    if (m_selectedId.isNull())
        return;
    for (Annotation &a : m_annotations) {
        if (a.id == m_selectedId) {
            pushUndo();
            change(a);
            return;
        }
    }
}

int EditorModel::nextStepNumber() const
{
    int highest = 0;
    for (const Annotation &a : m_annotations)
        if (a.kind == Annotation::Kind::Step)
            highest = std::max(highest, a.number);
    return highest + 1;
}

void EditorModel::addStep(QPointF center)
{
    add(Annotation::step(center, nextStepNumber(), fontSize() * 1.35, color()));
}

void EditorModel::add(const Annotation &annotation)
{
    pushUndo();
    m_annotations.append(annotation);
    emit changed();
}

void EditorModel::replace(const Annotation &annotation)
{
    for (Annotation &a : m_annotations) {
        if (a.id == annotation.id) {
            if (a == annotation)
                return;
            pushUndo();
            a = annotation;
            emit changed();
            return;
        }
    }
}

void EditorModel::deleteSelection()
{
    if (m_selectedId.isNull())
        return;
    pushUndo();
    const QUuid id = m_selectedId;
    m_annotations.removeIf([id](const Annotation &a) { return a.id == id; });
    m_selectedId = QUuid();
    emit changed();
}

std::optional<Annotation> EditorModel::topAnnotation(QPointF point, qreal tolerance) const
{
    for (auto it = m_annotations.crbegin(); it != m_annotations.crend(); ++it)
        if (it->hitTest(point, tolerance))
            return *it;
    return std::nullopt;
}

void EditorModel::moveAnnotation(const QUuid &id, QPointF delta)
{
    for (Annotation &a : m_annotations)
        if (a.id == id)
            a.move(delta);
    emit changed();
}

void EditorModel::pushUndo()
{
    m_undo.append(snapshot());
    m_redo.clear();
}

void EditorModel::undo()
{
    if (m_undo.isEmpty())
        return;
    m_redo.append(snapshot());
    restore(m_undo.takeLast());
}

void EditorModel::redo()
{
    if (m_redo.isEmpty())
        return;
    m_undo.append(snapshot());
    restore(m_redo.takeLast());
}

void EditorModel::restore(const Snapshot &s)
{
    m_annotations = s.annotations;
    m_crop = s.crop;
    m_showsShadow = s.showsShadow;
    m_selectedId = QUuid();
    if (m_tool == EditorTool::Crop)
        m_draftCrop = m_crop;
    emit changed();
}

bool EditorModel::hasEdits() const
{
    return !m_annotations.isEmpty() || m_crop.has_value() || m_showsShadow != m_initialShadow
        || (m_tool == EditorTool::Crop && m_draftCrop != m_crop);
}

QImage EditorModel::render(bool shadowed)
{
    // Export from a closed draft state, so a pending crop still counts.
    std::optional<QRectF> crop = m_crop;
    if (m_tool == EditorTool::Crop)
        crop = m_draftCrop;
    QImage image = EditorRenderer::exportImage(m_base, [this]() -> const QImage & { return blurredImage(); }, m_annotations, crop);
    if (image.isNull() || !shadowed || !m_showsShadow)
        return image;
    return Shadow::apply(image, m_scale);
}
