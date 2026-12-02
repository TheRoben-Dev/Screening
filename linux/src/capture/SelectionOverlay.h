#pragma once

#include "ScreenCapture.h"

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

class QPainter;

class SelectionOverlay;

/// Full-screen surfaces showing the frozen desktop, one per screen, for dragging out a selection.
/// In the spirit of lifting a subject in Photos: the screen recedes, and what's selected gets a soft
/// luminous edge with a shimmer running around it.
class SelectionSession : public QObject {
    Q_OBJECT
public:
    struct Result {
        int screenIndex;
        QRect rect; // Logical pixels within that screen
    };
    using Callback = std::function<void(std::optional<Result>)>;

    SelectionSession(const QList<FrozenScreen> &screens, Callback callback);
    void finish(std::optional<Result> result);
    void clearSelections(SelectionOverlay *keeper);

private:
    QList<SelectionOverlay *> m_overlays;
    Callback m_callback;
    bool m_finished = false;
};


class SelectionOverlay : public QWidget {
    Q_OBJECT
public:
    using Result = SelectionSession::Result;
    static void run(const QList<FrozenScreen> &screens, const SelectionSession::Callback &callback);

    SelectionOverlay(SelectionSession *session, int index, const FrozenScreen &frozen);
    void clearSelection();
    /// For tests and screenshots of the overlay itself.
    void setSelection(const QRect &rect);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    QRect selection() const;
    void paintNightgrid(QPainter &painter);

    SelectionSession *m_session;
    int m_index;
    QImage m_image;
    QPointF m_start, m_current;
    bool m_dragging = false;
    bool m_hasSelection = false;
    QPoint m_hover{-1, -1};
    QTimer m_animation;
    QElapsedTimer m_clock;
};
