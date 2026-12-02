#include "EditorToolbar.h"

#include "Glass.h"

#include <QHelpEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

namespace {
constexpr qreal kHeight = 44;      // Capsule height
constexpr qreal kButton = 34;      // Round button
constexpr qreal kPad = 5;          // Inside a capsule
constexpr qreal kGap = 2;          // Between buttons
constexpr qreal kGroupGap = 10;    // Between capsules
constexpr qreal kShadowRoom = 6;   // Below the capsules, for their contact shadow
}

EditorToolbar::EditorToolbar(EditorModel *model, QWidget *parent)
    : QWidget(parent)
    , m_model(model)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    setFocusPolicy(Qt::NoFocus);
    connect(model, &EditorModel::changed, this, [this] { relayout(m_available); });
    connect(model, &EditorModel::toolChanged, this, [this] { relayout(m_available); });
}

void EditorToolbar::setBlurred(bool blurred)
{
    m_blurred = blurred;
    update();
}

QList<EditorToolbar::Group> EditorToolbar::buildGroups(bool compact) const
{
    QList<Group> groups;
    EditorModel *model = m_model;

    // Tools.
    Group tools;
    for (const ToolInfo &info : allTools()) {
        if (!info.everyday && !model->showsAllTools())
            continue;
        Item item;
        item.icon = [&] {
            switch (info.tool) {
            case EditorTool::Select: return Icon::Select;
            case EditorTool::Crop: return Icon::Crop;
            case EditorTool::Pen: return Icon::Pen;
            case EditorTool::Arrow: return Icon::Arrow;
            case EditorTool::Box: return Icon::Box;
            case EditorTool::Text: return Icon::Text;
            case EditorTool::Step: return Icon::Step;
            case EditorTool::Highlight: return Icon::Highlight;
            case EditorTool::Blur: return Icon::Blur;
            }
            return Icon::Select;
        }();
        item.tooltip = QStringLiteral("%1  (%2)").arg(info.title, info.shortcut.toUpper());
        item.checked = model->tool() == info.tool;
        const EditorTool tool = info.tool;
        item.action = [model, tool] { model->choose(tool); };
        tools.items << item;
    }
    Item more;
    more.icon = model->showsAllTools() ? Icon::Less : Icon::More;
    more.tooltip = model->showsAllTools() ? tr("Fewer Tools") : tr("More Tools");
    more.action = [model] { model->setShowsAllTools(!model->showsAllTools()); };
    tools.items << more;
    groups << tools;

    // Style, or crop controls.
    if (model->tool() == EditorTool::Crop) {
        Group crop;
        Item reset;
        reset.kind = Kind::Label;
        reset.label = tr("Reset");
        reset.icon = Icon::Reset;
        reset.tooltip = tr("Use the whole image");
        reset.enabled = model->draftCrop().has_value();
        reset.action = [model] { model->resetCrop(); };
        Item apply;
        apply.kind = Kind::Label;
        apply.label = tr("Apply");
        apply.icon = Icon::Check;
        apply.tooltip = tr("Apply the crop  (Enter)");
        apply.action = [model] { model->applyCrop(); };
        if (compact) {
            reset.kind = apply.kind = Kind::Icon;
        }
        crop.items << reset << apply;
        groups << crop;
    } else if (model->usesStyle()) {
        Group style;
        Item color;
        color.kind = Kind::Color;
        color.tooltip = tr("Color and Size");
        style.items << color;
        groups << style;
    }

    QList<Item> history;
    if (model->showsAllTools()) {
        Item undo;
        undo.icon = Icon::Undo;
        undo.tooltip = tr("Undo  (Ctrl+Z)");
        undo.enabled = model->canUndo();
        undo.action = [model] { model->undo(); };
        Item redo;
        redo.icon = Icon::Redo;
        redo.tooltip = tr("Redo  (Ctrl+Shift+Z)");
        redo.enabled = model->canRedo();
        redo.action = [model] { model->redo(); };
        Item shadow;
        shadow.icon = Icon::Shadow;
        shadow.tooltip = model->showsShadow() ? tr("Remove Shadow  (S)") : tr("Add Shadow  (S)");
        shadow.checked = model->showsShadow();
        shadow.action = [model] { model->toggleShadow(); };
        history << undo << redo << shadow;
    }

    const EditorToolbar *self = this;
    Item pin;
    pin.icon = Icon::Pin;
    pin.tooltip = tr("Pin to Screen  (Ctrl+P)");
    pin.action = [self] { emit const_cast<EditorToolbar *>(self)->pinRequested(); };
    Item copy;
    copy.icon = Icon::Copy;
    copy.tooltip = tr("Copy  (Ctrl+C)");
    copy.action = [self] { emit const_cast<EditorToolbar *>(self)->copyRequested(); };
    Item trash;
    trash.icon = Icon::Trash;
    trash.tooltip = tr("Move Screenshot to Trash");
    trash.action = [self] { emit const_cast<EditorToolbar *>(self)->deleteRequested(); };

    if (compact) {
        // History and actions share one menu.
        Group actions;
        Item menu;
        menu.icon = Icon::More;
        menu.label = QStringLiteral("⋯");
        menu.tooltip = tr("Actions");
        actions.items << menu;
        groups << actions;
    } else {
        if (!history.isEmpty()) {
            Group h;
            h.items = history;
            groups << h;
        }
        Group actions;
        actions.items << pin << copy << trash;
        groups << actions;
    }

    Group done;
    done.plain = true;
    Item doneItem;
    doneItem.kind = Kind::Done;
    doneItem.label = tr("Done");
    doneItem.tooltip = tr("Save and Close  (Ctrl+S)");
    doneItem.action = [self] { emit const_cast<EditorToolbar *>(self)->doneRequested(); };
    done.items << doneItem;
    groups << done;
    return groups;
}

qreal EditorToolbar::measure(const QList<Group> &groups)
{
    qreal width = 0;
    QFont font;
    font.setPixelSize(13);
    font.setWeight(QFont::DemiBold);
    const QFontMetricsF metrics(font);
    for (const Group &group : groups) {
        qreal w = group.plain ? 0 : kPad * 2;
        for (const Item &item : group.items) {
            switch (item.kind) {
            case Kind::Icon: w += kButton; break;
            case Kind::Color: w += kButton; break;
            case Kind::Label: w += metrics.horizontalAdvance(item.label) + 46; break;
            case Kind::Done: w += metrics.horizontalAdvance(item.label) + 36; break;
            }
        }
        w += kGap * std::max<qsizetype>(0, group.items.size() - 1);
        width += w;
    }
    return width + kGroupGap * std::max<qsizetype>(0, groups.size() - 1);
}

void EditorToolbar::relayout(int availableWidth)
{
    m_available = availableWidth;
    m_compact = measure(buildGroups(false)) > availableWidth;
    m_groups = buildGroups(m_compact);
    layoutGroups();
    m_hover = -1;
    update();
    emit glassChanged();
}

void EditorToolbar::layoutGroups()
{
    QFont font;
    font.setPixelSize(13);
    font.setWeight(QFont::DemiBold);
    const QFontMetricsF metrics(font);
    qreal x = 1;
    for (Group &group : m_groups) {
        const qreal start = x;
        if (!group.plain)
            x += kPad;
        for (int i = 0; i < group.items.size(); ++i) {
            Item &item = group.items[i];
            qreal w = kButton;
            if (item.kind == Kind::Label) w = metrics.horizontalAdvance(item.label) + 46;
            if (item.kind == Kind::Done) w = metrics.horizontalAdvance(item.label) + 36;
            const qreal h = item.kind == Kind::Done ? kHeight : kButton;
            item.rect = QRectF(x, 1 + (kHeight - h) / 2, w, h);
            x += w + (i + 1 < group.items.size() ? kGap : 0);
        }
        if (!group.plain)
            x += kPad;
        group.rect = QRectF(start, 1, x - start, kHeight);
        x += kGroupGap;
    }
    resize(int(std::ceil(x - kGroupGap + 1)), int(kHeight + 2 + kShadowRoom));
}

QRegion EditorToolbar::glassRegion() const
{
    QRegion region;
    const bool square = Nightgrid::active();
    for (const Group &group : m_groups) {
        QPainterPath path;
        if (square)
            path.addRect(group.rect);
        else
            path.addRoundedRect(group.rect, kHeight / 2, kHeight / 2);
        region += QRegion(path.toFillPolygon().toPolygon());
    }
    return region;
}

const EditorToolbar::Item *EditorToolbar::itemAt(QPointF pos) const
{
    for (const Group &group : m_groups)
        for (const Item &item : group.items)
            if (item.rect.contains(pos))
                return &item;
    return nullptr;
}

void EditorToolbar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    if (Nightgrid::active()) {
        paintNightgrid(p);
        return;
    }
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = Glass::isDark(this);
    const QColor fg = Glass::foreground(dark);
    QFont font;
    font.setPixelSize(13);
    font.setWeight(QFont::DemiBold);
    p.setFont(font);

    int index = 0;
    for (const Group &group : m_groups) {
        if (!group.plain) {
            QPainterPath capsule;
            capsule.addRoundedRect(group.rect, kHeight / 2, kHeight / 2);
            Glass::paint(p, capsule, dark, m_blurred);
        }
        for (const Item &item : group.items) {
            const bool hovered = index == m_hover && item.enabled;
            const bool pressed = index == m_pressed && item.enabled;
            QColor ink = fg;
            if (!item.enabled)
                ink.setAlphaF(0.3);
            switch (item.kind) {
            case Kind::Icon: {
                if (item.checked) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(Glass::accent());
                    p.drawEllipse(item.rect.adjusted(1, 1, -1, -1));
                    ink = Qt::white;
                } else if (hovered || pressed) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(dark ? QColor(255, 255, 255, pressed ? 50 : 30) : QColor(0, 0, 0, pressed ? 34 : 18));
                    p.drawEllipse(item.rect.adjusted(1, 1, -1, -1));
                }
                paintIcon(p, item.icon, item.rect.adjusted(8, 8, -8, -8), ink);
                break;
            }
            case Kind::Color: {
                const QRectF dot = item.rect.adjusted(6, 6, -6, -6);
                if (hovered) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(dark ? QColor(255, 255, 255, 30) : QColor(0, 0, 0, 18));
                    p.drawEllipse(item.rect.adjusted(1, 1, -1, -1));
                }
                p.setPen(QPen(QColor(255, 255, 255, 200), 1.5));
                p.setBrush(colorValue(m_model->color()));
                p.drawEllipse(dot);
                break;
            }
            case Kind::Label: {
                QPainterPath pill;
                pill.addRoundedRect(item.rect.adjusted(1, 1, -1, -1), item.rect.height() / 2, item.rect.height() / 2);
                if (hovered || pressed)
                    p.fillPath(pill, dark ? QColor(255, 255, 255, pressed ? 50 : 30) : QColor(0, 0, 0, pressed ? 34 : 18));
                paintIcon(p, item.icon, QRectF(item.rect.left() + 8, item.rect.top() + 9, 16, 16), ink);
                p.setPen(ink);
                p.drawText(item.rect.adjusted(30, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft, item.label);
                break;
            }
            case Kind::Done: {
                QPainterPath pill;
                pill.addRoundedRect(item.rect, item.rect.height() / 2, item.rect.height() / 2);
                QColor fill = Glass::accent();
                if (pressed) fill = fill.darker(115);
                else if (hovered) fill = fill.lighter(110);
                p.fillPath(pill, fill);
                p.setPen(QPen(QColor(255, 255, 255, 70), 1));
                p.setBrush(Qt::NoBrush);
                p.drawPath(pill);
                p.setPen(Qt::white);
                p.drawText(item.rect, Qt::AlignCenter, item.label);
                break;
            }
            }
            ++index;
        }
    }
}

void EditorToolbar::paintNightgrid(QPainter &p)
{
    int index = 0;
    for (const Group &group : m_groups) {
        if (!group.plain)
            Nightgrid::panel(p, group.rect);
        for (const Item &item : group.items) {
            const bool hovered = index == m_hover && item.enabled;
            const bool pressed = index == m_pressed && item.enabled;
            QColor ink = item.enabled ? Nightgrid::paper() : Nightgrid::paper3();
            const QRectF cell = item.rect.adjusted(1, 1, -1, -1);
            switch (item.kind) {
            case Kind::Icon:
                // Active is inverted, not coloured: Paper ground, Ink glyph.
                if (item.checked || pressed) {
                    p.fillRect(cell, Nightgrid::paper());
                    ink = Nightgrid::ink0();
                } else if (hovered) {
                    p.fillRect(cell, Nightgrid::ink2());
                }
                p.setRenderHint(QPainter::Antialiasing);
                paintIcon(p, item.icon, item.rect.adjusted(8, 8, -8, -8), ink);
                p.setRenderHint(QPainter::Antialiasing, false);
                break;
            case Kind::Color: {
                if (hovered)
                    p.fillRect(cell, Nightgrid::ink2());
                const QRectF swatch = QRectF(0, 0, 16, 16).translated(item.rect.center() - QPointF(8, 8));
                p.fillRect(swatch, colorValue(m_model->color()));
                p.setPen(QPen(Nightgrid::rule(), 1));
                p.setBrush(Qt::NoBrush);
                p.drawRect(swatch.adjusted(0, 0, -1, -1));
                break;
            }
            case Kind::Label:
                if (hovered || pressed)
                    p.fillRect(cell, pressed ? Nightgrid::paper() : Nightgrid::ink2());
                p.setFont(Nightgrid::mono(11, true));
                p.setPen(pressed ? Nightgrid::ink0() : ink);
                p.drawText(item.rect, Qt::AlignCenter, item.label);
                break;
            case Kind::Done: {
                QColor fill = Nightgrid::signal();
                if (pressed)
                    fill = fill.darker(115);
                p.fillRect(item.rect.toAlignedRect(), fill);
                p.setFont(Nightgrid::mono(12, true));
                p.setPen(Nightgrid::paper());
                p.drawText(item.rect, Qt::AlignCenter, item.label);
                break;
            }
            }
            ++index;
        }
    }
}

bool EditorToolbar::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        auto *help = static_cast<QHelpEvent *>(event);
        if (const Item *item = itemAt(help->pos()))
            QToolTip::showText(help->globalPos(), item->tooltip, this, item->rect.toRect());
        else
            QToolTip::hideText();
        return true;
    }
    return QWidget::event(event);
}

void EditorToolbar::mouseMoveEvent(QMouseEvent *event)
{
    int index = 0, found = -1;
    for (const Group &group : m_groups)
        for (const Item &item : group.items) {
            if (item.rect.contains(event->position()))
                found = index;
            ++index;
        }
    if (found != m_hover) {
        m_hover = found;
        update();
    }
}

void EditorToolbar::leaveEvent(QEvent *)
{
    m_hover = -1;
    update();
}

void EditorToolbar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    m_pressed = m_hover;
    update();
}

void EditorToolbar::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    const int pressed = m_pressed;
    m_pressed = -1;
    update();
    int index = 0;
    for (const Group &group : m_groups) {
        for (const Item &item : group.items) {
            if (index == pressed && item.rect.contains(event->position()) && item.enabled) {
                const QRectF anchor = item.rect;
                const auto action = item.action; // A copy: running it may rebuild the groups.
                if (item.kind == Kind::Color)
                    showStylePopup(anchor);
                else if (item.tooltip == tr("Actions"))
                    showActionsMenu(anchor);
                else if (action)
                    action();
                return;
            }
            ++index;
        }
    }
}

// MARK: Popups

namespace {
/// Colors and stroke sizes, in a small glass panel above the color button.
class StylePopup : public QWidget {
public:
    StylePopup(EditorModel *model, QWidget *parent)
        : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
        , m_model(model)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose);
        setMouseTracking(true);
        resize(6 * 30 + 24, 30 + 30 + 34);
    }

protected:
    QRectF colorRect(int i) const { return QRectF(12 + i * 30 + 4, 14, 22, 22); }
    QRectF sizeRect(int i) const { return QRectF(12 + 30 + i * 46, 54, 40, 28); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (Nightgrid::active()) {
            paintNightgrid(p);
            return;
        }
        const bool dark = Glass::isDark(this);
        QPainterPath shape;
        shape.addRoundedRect(QRectF(rect()).adjusted(2, 2, -2, -4), 20, 20);
        Glass::paint(p, shape, dark, false);
        const QList<AnnotationColor> colors = allAnnotationColors();
        for (int i = 0; i < colors.size(); ++i) {
            const QRectF r = colorRect(i);
            if (colors[i] == m_model->color()) {
                p.setPen(QPen(Glass::accent(), 2.5));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(r.adjusted(-3.5, -3.5, 3.5, 3.5));
            }
            p.setPen(QPen(dark ? QColor(255, 255, 255, 90) : QColor(0, 0, 0, 50), 1));
            p.setBrush(colorValue(colors[i]));
            p.drawEllipse(r);
        }
        const QList<StrokeSize> sizes = {StrokeSize::Small, StrokeSize::Medium, StrokeSize::Large};
        for (int i = 0; i < 3; ++i) {
            const QRectF r = sizeRect(i);
            if (sizes[i] == m_model->size()) {
                QPainterPath pill;
                pill.addRoundedRect(r, 14, 14);
                p.fillPath(pill, dark ? QColor(255, 255, 255, 40) : QColor(0, 0, 0, 22));
            }
            const qreal d = strokePoints(sizes[i]) + 3;
            p.setPen(Qt::NoPen);
            p.setBrush(Glass::foreground(dark));
            p.drawEllipse(r.center(), d / 2, d / 2);
        }
    }

    /// Square swatches and size blocks on Ink 0, the current ones framed in Paper.
    void paintNightgrid(QPainter &p)
    {
        p.setRenderHint(QPainter::Antialiasing, false);
        const QRectF body = QRectF(rect()).adjusted(2, 2, -2, -4);
        Nightgrid::panel(p, body, 1.0);
        Nightgrid::crosshairs(p, body.adjusted(4, 4, -4, -4), 0, 3, Nightgrid::paper3());
        const QList<AnnotationColor> colors = allAnnotationColors();
        for (int i = 0; i < colors.size(); ++i) {
            const QRect r = colorRect(i).adjusted(2, 2, -2, -2).toAlignedRect();
            p.fillRect(r, colorValue(colors[i]));
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(colors[i] == m_model->color() ? Nightgrid::paper() : Nightgrid::rule(), 1));
            if (colors[i] == m_model->color())
                p.drawRect(r.adjusted(-3, -3, 2, 2));
            else
                p.drawRect(r.adjusted(0, 0, -1, -1));
        }
        const QList<StrokeSize> sizes = {StrokeSize::Small, StrokeSize::Medium, StrokeSize::Large};
        for (int i = 0; i < 3; ++i) {
            const QRectF r = sizeRect(i);
            const bool current = sizes[i] == m_model->size();
            if (current)
                p.fillRect(r.adjusted(2, 0, -2, 0), Nightgrid::ink2());
            const qreal d = strokePoints(sizes[i]) + 3;
            p.fillRect(QRectF(r.center() - QPointF(d / 2, d / 2), QSizeF(d, d)),
                       current ? Nightgrid::paper() : Nightgrid::paper3());
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        const QList<AnnotationColor> colors = allAnnotationColors();
        for (int i = 0; i < colors.size(); ++i)
            if (colorRect(i).adjusted(-4, -4, 4, 4).contains(event->position())) {
                m_model->setColor(colors[i]);
                close();
                return;
            }
        const QList<StrokeSize> sizes = {StrokeSize::Small, StrokeSize::Medium, StrokeSize::Large};
        for (int i = 0; i < 3; ++i)
            if (sizeRect(i).contains(event->position())) {
                m_model->setSize(sizes[i]);
                update();
                return;
            }
    }

private:
    EditorModel *m_model;
};
}

void EditorToolbar::showStylePopup(const QRectF &anchor)
{
    auto *popup = new StylePopup(m_model, this);
    const QPoint above = mapToGlobal(QPoint(int(anchor.center().x() - popup->width() / 2), int(anchor.top()) - popup->height() - 8));
    popup->move(above);
    popup->show();
}

void EditorToolbar::showActionsMenu(const QRectF &anchor)
{
    QMenu menu(this);
    EditorModel *model = m_model;
    if (model->showsAllTools()) {
        menu.addAction(makeIcon(Icon::Undo, palette().color(QPalette::Text)), tr("Undo"), QKeySequence::Undo, model, &EditorModel::undo)
            ->setEnabled(model->canUndo());
        menu.addAction(makeIcon(Icon::Redo, palette().color(QPalette::Text)), tr("Redo"), QKeySequence::Redo, model, &EditorModel::redo)
            ->setEnabled(model->canRedo());
        QAction *shadow = menu.addAction(tr("Shadow"), model, &EditorModel::toggleShadow);
        shadow->setCheckable(true);
        shadow->setChecked(model->showsShadow());
        menu.addSeparator();
    }
    menu.addAction(makeIcon(Icon::Pin, palette().color(QPalette::Text)), tr("Pin to Screen"), this, &EditorToolbar::pinRequested);
    menu.addAction(makeIcon(Icon::Copy, palette().color(QPalette::Text)), tr("Copy"), this, &EditorToolbar::copyRequested);
    menu.addAction(makeIcon(Icon::Trash, palette().color(QPalette::Text)), tr("Move to Trash"), this, &EditorToolbar::deleteRequested);
    menu.exec(mapToGlobal(QPoint(int(anchor.left()), int(anchor.top()))) - QPoint(0, menu.sizeHint().height() + 6));
}
