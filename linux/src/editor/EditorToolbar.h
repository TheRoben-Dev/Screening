#pragma once

#include "EditorModel.h"
#include "Icons.h"

#include <QPainterPath>
#include <QVariantAnimation>
#include <QWidget>
#include <functional>

/// One glass strip under the image. Crop, pen, arrow, rectangle and text are always on it, with the
/// color, Pin, Copy, Delete and Done. The chevron slides out select, steps, highlight and blur, plus
/// undo, redo and the shadow toggle. When the window gets narrow, the actions fold into a menu.
class EditorToolbar : public QWidget {
    Q_OBJECT
public:
    explicit EditorToolbar(EditorModel *model, QWidget *parent = nullptr);

    /// The capsules, in this widget's coordinates, for the compositor to blur behind.
    QRegion glassRegion() const;
    /// Lays out for the room available and resizes to fit.
    void relayout(int availableWidth);
    void setBlurred(bool blurred);

signals:
    void copyRequested();
    void pinRequested();
    void deleteRequested();
    void doneRequested();
    void glassChanged();

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *) override;
    bool event(QEvent *event) override;

private:
    enum class Kind { Icon, Color, Label, Done };
    struct Item {
        Kind kind = Kind::Icon;
        Icon icon = Icon::Select;
        QString label;
        QString tooltip;
        bool checked = false;
        bool enabled = true;
        std::function<void()> action;
        QRectF rect;
        QString key;        // Stays the same across layouts, so the item can move rather than reappear.
        qreal opacity = 1;  // Below 1 while fading in or out.
    };
    struct Group {
        QList<Item> items;
        QRectF rect;
        bool plain = false; // The Done button draws its own capsule.
        QString key;
        qreal opacity = 1;
        bool ghost = false; // Only holds items fading out, clipped to `rect`; no capsule of its own.
    };

    /// The layout as it looks right now: m_groups while still, or partway from m_from while animating.
    /// Items and groups on their way out go to `ghosts`.
    QList<Group> displayGroups(QList<Group> *ghosts = nullptr) const;
    QRectF displaySelection() const;
    qreal displayWidth() const;
    /// Where the laid-out content sits in the widget: centred, since the widget can be wider mid-animation.
    QPointF contentOffset() const;
    static QRectF selectionRect(const QList<Group> &groups);
    static qreal contentWidth(const QList<Group> &groups);

    void paintGlass(QPainter &painter, const QList<Group> &groups, bool ghosts);
    /// The Nightgrid toolbar: square hairline panels, the active tool inverted, Done the one red mark.
    void paintNightgrid(QPainter &painter, const QList<Group> &groups, bool ghosts);

    QList<Group> buildGroups(bool compact) const;
    static qreal measure(const QList<Group> &groups);
    void layoutGroups();
    const Item *itemAt(QPointF pos) const;
    void showStylePopup(const QRectF &anchor);
    void showActionsMenu(const QRectF &anchor);

    EditorModel *m_model;
    QList<Group> m_groups;
    int m_available = 0;
    bool m_compact = false;
    bool m_blurred = false;
    int m_hover = -1;
    int m_pressed = -1;

    // Like the Mac's SwiftUI toolbar: groups and items glide to their new places, the strip grows and
    // shrinks around tools sliding out of it, and the tool highlight moves between tools.
    QVariantAnimation m_animation;
    qreal m_progress = 1;
    QList<Group> m_from;
    QRectF m_selectionFrom;
};
