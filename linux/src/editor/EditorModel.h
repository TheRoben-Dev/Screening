#pragma once

#include "Annotation.h"

#include <QObject>
#include <optional>

enum class EditorTool { Select, Crop, Pen, Arrow, Box, Text, Step, Highlight, Blur };

struct ToolInfo {
    EditorTool tool;
    QString title;
    QChar shortcut;
    /// On the toolbar from the start. The others wait behind its More Tools button.
    bool everyday;
};
const QList<ToolInfo> &allTools();
const ToolInfo &toolInfo(EditorTool tool);

enum class StrokeSize { Small, Medium, Large };
qreal strokePoints(StrokeSize size);
qreal fontPoints(StrokeSize size);

/// The editor's state, free of any widget, so it can be tested on its own.
class EditorModel : public QObject {
    Q_OBJECT
public:
    EditorModel(const QImage &image, qreal scale, bool showsShadow, QObject *parent = nullptr);

    const QImage &base() const { return m_base; }
    qreal imageScale() const { return m_scale; }
    const QImage &blurredImage();
    QRectF fullRect() const { return QRectF(m_base.rect()); }
    /// What the canvas shows: everything while cropping, otherwise the crop.
    QRectF displayRect() const;

    const QList<Annotation> &annotations() const { return m_annotations; }
    std::optional<QRectF> crop() const { return m_crop; }
    std::optional<QRectF> draftCrop() const { return m_draftCrop; }
    void setDraftCrop(std::optional<QRectF> rect);
    std::optional<Annotation> draft() const { return m_draft; }
    void setDraft(std::optional<Annotation> draft);

    bool showsShadow() const { return m_showsShadow; }
    void toggleShadow();
    /// Cropping needs the whole image in view, so the shadow steps aside for it.
    bool previewsShadow() const { return m_showsShadow && m_tool != EditorTool::Crop; }
    /// The current image with its shadow, for the canvas to draw behind the live content.
    const QImage &shadowBackdrop();

    QUuid selectedId() const { return m_selectedId; }
    void setSelectedId(const QUuid &id);
    QUuid editingTextId() const { return m_editingTextId; }
    void setEditingTextId(const QUuid &id);

    EditorTool tool() const { return m_tool; }
    void choose(EditorTool tool);
    bool showsAllTools() const { return m_showsAllTools; }
    /// Hiding the extra tools also puts down one of them, since its button would vanish.
    void setShowsAllTools(bool shows);

    void applyCrop();
    void resetCrop();
    void cancelCrop();

    AnnotationColor color() const;
    void setColor(AnnotationColor color);
    StrokeSize size() const { return m_size; }
    void setSize(StrokeSize size);
    qreal lineWidth() const { return strokePoints(m_size) * m_scale; }
    qreal fontSize() const { return fontPoints(m_size) * m_scale; }
    bool usesStyle() const { return m_tool != EditorTool::Blur && m_tool != EditorTool::Crop; }

    /// Counts from the highest step left, so deleting one never produces a duplicate.
    int nextStepNumber() const;
    void addStep(QPointF center);
    void add(const Annotation &annotation);
    void replace(const Annotation &annotation);
    void deleteSelection();
    std::optional<Annotation> topAnnotation(QPointF point, qreal tolerance) const;
    /// Moves without recording an undo step; call pushUndo() once before a drag.
    void moveAnnotation(const QUuid &id, QPointF delta);

    void pushUndo();
    void undo();
    void redo();
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool hasEdits() const;

    /// The finished image, with the pending crop and, if shadowed, the shadow.
    QImage render(bool shadowed = true);

signals:
    void changed();
    void toolChanged();

private:
    struct Snapshot {
        QList<Annotation> annotations;
        std::optional<QRectF> crop;
        bool showsShadow;
    };
    Snapshot snapshot() const { return {m_annotations, m_crop, m_showsShadow}; }
    void restore(const Snapshot &snapshot);
    void commitDraftCrop();
    void applyStyleToSelection(const std::function<void(Annotation &)> &change);

    QImage m_base;
    qreal m_scale;
    QImage m_blurred;
    QImage m_backdrop;
    std::optional<QRectF> m_backdropCrop;
    bool m_backdropValid = false;

    QList<Annotation> m_annotations;
    std::optional<QRectF> m_crop;
    std::optional<QRectF> m_draftCrop;
    std::optional<Annotation> m_draft;
    bool m_showsShadow;
    bool m_initialShadow;
    QUuid m_selectedId;
    QUuid m_editingTextId;
    EditorTool m_tool = EditorTool::Arrow;
    EditorTool m_toolBeforeCrop = EditorTool::Arrow;
    bool m_showsAllTools = false;
    AnnotationColor m_penColor = AnnotationColor::Red;
    AnnotationColor m_markerColor = AnnotationColor::Yellow;
    StrokeSize m_size = StrokeSize::Medium;
    QList<Snapshot> m_undo, m_redo;
};
