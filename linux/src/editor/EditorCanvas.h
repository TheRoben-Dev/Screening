#pragma once

#include "EditorModel.h"

#include <QWidget>

class QLineEdit;

/// Draws the screenshot with its annotations and turns mouse and keys into edits.
/// Empty space around the image belongs to the window: dragging it moves the window, and its
/// edges resize it, since the editor has no title bar or frame.
class EditorCanvas : public QWidget {
    Q_OBJECT
public:
    explicit EditorCanvas(EditorModel *model, QWidget *parent = nullptr);

    /// Room kept free at the bottom for the toolbar, in logical pixels.
    void setBottomInset(int inset);
    /// Where the image is drawn, in widget coordinates (without its shadow).
    QRectF imageRect() const;
    /// The image plus its shadow, when the shadow shows.
    QRectF contentRect() const;
    void finishTextEditing();
    bool isEditingText() const { return m_textField != nullptr; }

signals:
    void escapePressed();
    void copyRequested();
    void pinRequested();
    void saveRequested();
    void closeRequested();
    void geometryChanged();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class Drag { None, Drawing, Moving, CropNew, CropMove, CropResize };

    struct Layout {
        qreal viewScale = 1;    // Widget pixels per image pixel
        QRectF image;           // Display rect, in widget coordinates
        QRectF content;         // With the shadow, if it shows
    };
    Layout layout() const;
    QPointF toImage(QPointF widgetPoint) const;
    QPointF toWidget(QPointF imagePoint) const;
    Qt::Edges resizeEdges(QPointF pos) const;
    void updateCursor(QPointF pos);
    void beginTextEditing(QPointF imagePoint, const std::optional<Annotation> &existing);
    void cancelTextEditing();
    std::optional<QRectF> cropHandleAnchor(QPointF imagePoint) const;

    EditorModel *m_model;
    int m_bottomInset = 0;
    Drag m_drag = Drag::None;
    QPointF m_dragStart;
    QPointF m_lastPoint;
    QRectF m_cropOriginal;
    QPointF m_cropAnchor;
    bool m_movePushedUndo = false;

    QLineEdit *m_textField = nullptr;
    QPointF m_textOrigin;
    qreal m_textFontSize = 0;
    AnnotationColor m_textColor = AnnotationColor::Red;
    std::optional<Annotation> m_replacingText;
};
