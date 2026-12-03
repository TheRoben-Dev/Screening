#include "EditorToolbar.h"

#include "Glass.h"
#include "app/Platform.h"

#include <QHelpEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include <cmath>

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
    m_animation.setDuration(300);
    m_animation.setEasingCurve(QEasingCurve::OutCubic);
    m_animation.setStartValue(0.0);
    m_animation.setEndValue(1.0);
    connect(&m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        m_progress = value.toReal();
        update();
        emit glassChanged(); // The compositor's blur follows the capsules as they move.
    });
    connect(&m_animation, &QVariantAnimation::finished, this, [this] {
        m_progress = 1;
        m_from.clear();
        resize(int(std::ceil(contentWidth(m_groups) + 1)), height());
        update();
        emit glassChanged();
    });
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
        item.key = QStringLiteral("tool:%1").arg(int(info.tool));
        item.checked = model->tool() == info.tool;
        const EditorTool tool = info.tool;
        item.action = [model, tool] { model->choose(tool); };
        tools.items << item;
    }
    Item more;
    more.icon = model->showsAllTools() ? Icon::Less : Icon::More;
    more.tooltip = model->showsAllTools() ? tr("Fewer Tools") : tr("More Tools");
    more.action = [model] { model->setShowsAllTools(!model->showsAllTools()); };
    more.key = QStringLiteral("more");
    tools.items << more;
    tools.key = QStringLiteral("tools");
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
        reset.key = QStringLiteral("reset");
        apply.key = QStringLiteral("apply");
        crop.key = QStringLiteral("crop");
        crop.items << reset << apply;
        groups << crop;
    } else if (model->usesStyle()) {
        Group style;
        Item color;
        color.kind = Kind::Color;
        color.tooltip = tr("Color and Size");
        color.key = QStringLiteral("color");
        style.key = QStringLiteral("style");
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
        undo.key = QStringLiteral("undo");
        redo.key = QStringLiteral("redo");
        shadow.key = QStringLiteral("shadow");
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
    pin.key = QStringLiteral("pin");
    copy.key = QStringLiteral("copy");
    trash.key = QStringLiteral("trash");

    if (compact) {
        // History and actions share one menu.
        Group actions;
        Item menu;
        menu.icon = Icon::More;
        menu.label = QStringLiteral("⋯");
        menu.tooltip = tr("Actions");
        menu.key = QStringLiteral("menu");
        actions.key = QStringLiteral("menu");
        actions.items << menu;
        groups << actions;
    } else {
        if (!history.isEmpty()) {
            Group h;
            h.key = QStringLiteral("history");
            h.items = history;
            groups << h;
        }
        Group actions;
        actions.key = QStringLiteral("actions");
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
    doneItem.key = QStringLiteral("done");
    done.key = QStringLiteral("done");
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
    // What's on screen now, which is where any movement starts from.
    const bool wasEmpty = m_groups.isEmpty();
    const QList<Group> before = m_animation.state() == QAbstractAnimation::Running ? displayGroups() : m_groups;
    const QRectF selectionBefore = displaySelection();
    const qreal widthBefore = displayWidth();

    m_compact = measure(buildGroups(false)) > availableWidth;
    const QList<Group> previous = m_groups;
    m_groups = buildGroups(m_compact);
    layoutGroups();
    m_hover = -1;

    // Only a change of shape animates: new or removed items, or items that moved.
    auto shape = [](const QList<Group> &groups) {
        QStringList parts;
        for (const Group &group : groups) {
            parts << group.key + QLatin1Char('@') + QString::number(group.rect.width());
            for (const Item &item : group.items)
                parts << item.key + QLatin1Char('@') + QString::number(item.rect.x()) + (item.checked ? QStringLiteral("*") : QString());
        }
        return parts.join(QLatin1Char('|'));
    };
    const bool reshaped = shape(previous) != shape(m_groups);
    const qreal widthAfter = contentWidth(m_groups);
    const int h = int(kHeight + 2 + kShadowRoom);

    if (reshaped && !wasEmpty && isVisible() && !Platform::reducesMotion()) {
        m_from = before;
        m_selectionFrom = selectionBefore;
        m_progress = 0;
        // Wide enough for both layouts; the content stays centred, so the parent can keep centring us.
        resize(int(std::ceil(std::max(widthBefore, widthAfter) + 1)), h);
        m_animation.stop();
        m_animation.start();
    } else if (m_animation.state() != QAbstractAnimation::Running) {
        m_progress = 1;
        m_from.clear();
        resize(int(std::ceil(widthAfter + 1)), h);
    }
    update();
    emit glassChanged();
}

qreal EditorToolbar::contentWidth(const QList<Group> &groups)
{
    qreal right = 0;
    for (const Group &group : groups)
        if (!group.ghost)
            right = std::max(right, group.rect.right());
    return right;
}

QRectF EditorToolbar::selectionRect(const QList<Group> &groups)
{
    for (const Group &group : groups)
        if (group.key == QLatin1String("tools"))
            for (const Item &item : group.items)
                if (item.checked)
                    return item.rect;
    return {};
}

namespace {
QRectF lerp(const QRectF &a, const QRectF &b, qreal t)
{
    return QRectF(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t,
                  a.width() + (b.width() - a.width()) * t, a.height() + (b.height() - a.height()) * t);
}
}

QList<EditorToolbar::Group> EditorToolbar::displayGroups(QList<Group> *ghosts) const
{
    if (m_progress >= 1 || m_from.isEmpty())
        return m_groups;
    const qreal t = m_progress;
    auto findGroup = [](const QList<Group> &groups, const QString &key) -> const Group * {
        for (const Group &group : groups)
            if (group.key == key && !group.ghost)
                return &group;
        return nullptr;
    };
    auto findItem = [](const Group *group, const QString &key) -> const Item * {
        if (group)
            for (const Item &item : group->items)
                if (item.key == key)
                    return &item;
        return nullptr;
    };

    QList<Group> shown = m_groups;
    for (int g = 0; g < shown.size(); ++g) {
        Group &group = shown[g];
        const Group *old = findGroup(m_from, group.key);
        if (old) {
            group.rect = lerp(old->rect, group.rect, t);
        } else {
            // A new group opens up right after its neighbour, as the groups after it make room.
            const qreal left = g > 0 ? shown[g - 1].rect.right() + kGroupGap : group.rect.left();
            for (Item &item : group.items)
                item.rect.translate(left - group.rect.left(), 0); // Its items ride along with it.
            group.rect = QRectF(left, group.rect.y(), group.rect.width() * t, group.rect.height());
            group.opacity = t;
        }
        for (Item &item : group.items) {
            const Item *was = findItem(old, item.key);
            if (was) {
                item.rect = lerp(was->rect, item.rect, t);
                // The inverted look changes hands halfway, as the highlight passes.
                if (t < 0.5)
                    item.checked = was->checked;
            } else {
                item.opacity = t; // Revealed by its group growing around it.
            }
        }
        if (ghosts && old) {
            Group leaving;
            leaving.ghost = true;
            leaving.key = group.key;
            leaving.rect = group.rect;
            leaving.plain = group.plain;
            for (const Item &item : old->items)
                if (!findItem(&group, item.key)) {
                    Item gone = item;
                    gone.opacity = 1 - t;
                    gone.checked = item.checked && t < 0.5;
                    leaving.items << gone;
                }
            if (!leaving.items.isEmpty())
                ghosts->append(leaving);
        }
    }
    if (ghosts) {
        for (int g = 0; g < m_from.size(); ++g) {
            const Group &old = m_from[g];
            if (old.ghost || findGroup(m_groups, old.key))
                continue;
            // A group on its way out closes up against the group before it.
            qreal left = old.rect.left();
            for (int k = g - 1; k >= 0; --k)
                if (const Group *before = findGroup(shown, m_from[k].key)) {
                    left = before->rect.right() + kGroupGap;
                    break;
                }
            Group gone = old;
            gone.rect = QRectF(left, old.rect.y(), old.rect.width() * (1 - t), old.rect.height());
            for (Item &item : gone.items)
                item.rect.translate(left - old.rect.left(), 0);
            gone.opacity = 1 - t;
            gone.ghost = false;
            ghosts->append(gone);
        }
    }
    return shown;
}

QRectF EditorToolbar::displaySelection() const
{
    const QRectF to = selectionRect(m_groups);
    if (m_progress >= 1 || m_from.isEmpty() || m_selectionFrom.isNull() || to.isNull())
        return to;
    return lerp(m_selectionFrom, to, m_progress);
}

qreal EditorToolbar::displayWidth() const
{
    if (m_progress >= 1 || m_from.isEmpty())
        return contentWidth(m_groups);
    const qreal from = contentWidth(m_from), to = contentWidth(m_groups);
    return from + (to - from) * m_progress;
}

QPointF EditorToolbar::contentOffset() const
{
    return QPointF(std::round((width() - 1 - displayWidth()) / 2), 0);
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
}

QRegion EditorToolbar::glassRegion() const
{
    QRegion region;
    const bool square = Nightgrid::active();
    const QPointF offset = contentOffset();
    for (Group group : displayGroups()) {
        group.rect.translate(offset);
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
    pos -= contentOffset();
    for (const Group &group : m_groups)
        for (const Item &item : group.items)
            if (item.rect.contains(pos))
                return &item;
    return nullptr;
}

void EditorToolbar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.translate(contentOffset());
    QList<Group> ghosts;
    const QList<Group> groups = displayGroups(&ghosts);
    if (Nightgrid::active()) {
        paintNightgrid(p, groups, false);
        paintNightgrid(p, ghosts, true);
    } else {
        paintGlass(p, groups, false);
        paintGlass(p, ghosts, true);
    }
}

void EditorToolbar::paintGlass(QPainter &p, const QList<Group> &groups, bool ghosts)
{
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = Glass::isDark(this);
    const QColor fg = Glass::foreground(dark);
    QFont font;
    font.setPixelSize(13);
    font.setWeight(QFont::DemiBold);
    p.setFont(font);

    int index = 0;
    for (const Group &group : groups) {
        p.save();
        p.setOpacity(group.opacity);
        QPainterPath capsule;
        capsule.addRoundedRect(group.rect, kHeight / 2, kHeight / 2);
        if (!group.plain && !group.ghost)
            Glass::paint(p, capsule, dark, m_blurred);
        if (!group.plain)
            p.setClipPath(capsule); // Tools slide in and out of the strip, not over its edge.
        const bool tools = group.key == QLatin1String("tools");
        if (tools && !ghosts) {
            const QRectF selection = displaySelection();
            if (!selection.isNull()) {
                p.setPen(Qt::NoPen);
                p.setBrush(Glass::accent());
                p.drawEllipse(selection.adjusted(1, 1, -1, -1));
            }
        }
        for (const Item &item : group.items) {
            p.setOpacity(group.opacity * item.opacity);
            const bool hovered = !ghosts && index == m_hover && item.enabled;
            const bool pressed = !ghosts && index == m_pressed && item.enabled;
            QColor ink = fg;
            if (!item.enabled)
                ink.setAlphaF(0.3);
            switch (item.kind) {
            case Kind::Icon: {
                if (item.checked) {
                    // The tool highlight is drawn once for the group, so it can glide between tools.
                    if (!tools) {
                        p.setPen(Qt::NoPen);
                        p.setBrush(Glass::accent());
                        p.drawEllipse(item.rect.adjusted(1, 1, -1, -1));
                    }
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
        p.restore();
    }
}

void EditorToolbar::paintNightgrid(QPainter &p, const QList<Group> &groups, bool ghosts)
{
    int index = 0;
    for (const Group &group : groups) {
        p.save();
        p.setOpacity(group.opacity);
        if (!group.plain && !group.ghost)
            Nightgrid::panel(p, group.rect);
        if (!group.plain)
            p.setClipRect(group.rect.adjusted(1, 1, -1, -1));
        const bool tools = group.key == QLatin1String("tools");
        if (tools && !ghosts) {
            const QRectF selection = displaySelection();
            if (!selection.isNull())
                p.fillRect(selection.adjusted(1, 1, -1, -1), Nightgrid::paper());
        }
        for (const Item &item : group.items) {
            p.setOpacity(group.opacity * item.opacity);
            const bool hovered = !ghosts && index == m_hover && item.enabled;
            const bool pressed = !ghosts && index == m_pressed && item.enabled;
            QColor ink = item.enabled ? Nightgrid::paper() : Nightgrid::paper3();
            const QRectF cell = item.rect.adjusted(1, 1, -1, -1);
            switch (item.kind) {
            case Kind::Icon:
                // Active is inverted, not coloured: Paper ground, Ink glyph.
                if (item.checked || pressed) {
                    if (!tools || pressed)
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
        p.restore();
    }
}

bool EditorToolbar::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        auto *help = static_cast<QHelpEvent *>(event);
        if (const Item *item = itemAt(help->pos()))
            QToolTip::showText(help->globalPos(), item->tooltip, this, item->rect.translated(contentOffset()).toRect());
        else
            QToolTip::hideText();
        return true;
    }
    return QWidget::event(event);
}

void EditorToolbar::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF pos = event->position() - contentOffset();
    int index = 0, found = -1;
    for (const Group &group : m_groups)
        for (const Item &item : group.items) {
            if (item.rect.contains(pos))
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
            if (index == pressed && item.rect.contains(event->position() - contentOffset()) && item.enabled) {
                const QRectF anchor = item.rect.translated(contentOffset());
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
