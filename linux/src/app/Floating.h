#pragma once

#include <QImage>
#include <QString>
#include <QWidget>

/// A screenshot floating above everything, for reference while working. Drag to move,
/// right-click to copy or unpin, Esc or the hover button to close.
class PinnedImage : public QWidget {
    Q_OBJECT
public:
    static void pin(const QImage &image, qreal scale);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    PinnedImage(const QImage &image, qreal scale);
    QRectF closeButton() const;
    QRectF imageArea() const;

    QImage m_image;
    qreal m_scale;
    qreal m_zoom = 1;
    bool m_layer = false;
    bool m_hover = false;
    QMargins m_margins;
    QPointF m_dragStart;
    QMargins m_dragMargins;
    bool m_dragging = false;
};

/// A brief glass message for captures that otherwise leave nothing to see ("Text copied").
/// Falls back to a desktop notification where it can't float above other windows.
namespace GlassMessage {
void show(const QString &text);
}
