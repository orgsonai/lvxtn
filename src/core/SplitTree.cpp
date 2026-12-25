#include "SplitTree.h"

#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {
constexpr double least = 0.1; // つぶれて見えなくならないように

QRectF half(const QRectF &a, bool down, double part, bool first)
{
    if (down) {
        const double h = a.height() * part;
        return first ? QRectF(a.x(), a.y(), a.width(), h) : QRectF(a.x(), a.y() + h, a.width(), a.height() - h);
    }
    const double w = a.width() * part;
    return first ? QRectF(a.x(), a.y(), w, a.height()) : QRectF(a.x() + w, a.y(), a.width() - w, a.height());
}
} // namespace

void SplitTree::walk(const Node &node, const QRectF &area, const Visit &visit)
{
    visit(node, area);
    if (node.two.empty())
        return;
    walk(node.two[0], half(area, node.down, node.part, true), visit);
    walk(node.two[1], half(area, node.down, node.part, false), visit);
}

SplitTree::Node *SplitTree::find(Node &node, int tab)
{
    if (node.two.empty())
        return node.tab == tab ? &node : nullptr;
    Node *found = find(node.two[0], tab);
    return found ? found : find(node.two[1], tab);
}

SplitTree::Node *SplitTree::above(Node &node, int tab)
{
    for (Node &child : node.two) {
        if (child.two.empty() && child.tab == tab)
            return &node;
        if (Node *found = above(child, tab))
            return found;
    }
    return nullptr;
}

QList<int> SplitTree::tabs() const
{
    QList<int> all;
    walk(m_root, {0, 0, 1, 1}, [&](const Node &node, const QRectF &) {
        if (node.two.empty() && node.tab != 0)
            all << node.tab;
    });
    return all;
}

QRectF SplitTree::area(int tab) const
{
    QRectF found(0, 0, 1, 1);
    walk(m_root, found, [&](const Node &node, const QRectF &area) {
        if (node.two.empty() && node.tab == tab)
            found = area;
    });
    return found;
}

QList<SplitTree::Line> SplitTree::lines() const
{
    QList<Line> all;
    walk(m_root, {0, 0, 1, 1}, [&](const Node &node, const QRectF &area) {
        if (!node.two.empty())
            all << Line{area, node.down, node.part};
    });
    return all;
}

void SplitTree::setPart(int line, double part)
{
    int at = 0;
    const std::function<void(Node &)> look = [&](Node &node) { // walk と同じ順
        if (node.two.empty())
            return;
        if (at++ == line)
            node.part = std::clamp(part, least, 1 - least);
        for (Node &child : node.two)
            look(child);
    };
    look(m_root);
}

void SplitTree::put(int beside, int tab, Side side)
{
    Node *place = find(m_root, beside);
    if (!place || tab == 0 || find(m_root, tab))
        return;
    Node old;
    old.tab = beside;
    Node added;
    added.tab = tab;
    place->tab = 0;
    place->down = side == Above || side == Below;
    place->part = 0.5;
    const bool first = side == Left || side == Above;
    place->two = {first ? added : old, first ? old : added};
}

void SplitTree::remove(int tab)
{
    if (Node *node = above(m_root, tab)) {
        const Node &first = node->two[0];
        Node rest = first.two.empty() && first.tab == tab ? node->two[1] : first;
        *node = std::move(rest);
    } else if (m_root.two.empty() && m_root.tab == tab) {
        m_root.tab = 0;
    }
}

bool SplitTree::turn(int tab)
{
    Node *node = above(m_root, tab);
    if (node)
        node->down = !node->down;
    return node != nullptr;
}

int SplitTree::next(int tab) const
{
    Node copy = m_root;
    const Node *node = above(copy, tab);
    if (!node)
        return 0;
    const bool first = node->two[0].two.empty() && node->two[0].tab == tab;
    const Node *other = &node->two[first ? 1 : 0];
    while (!other->two.empty())
        other = &other->two[first ? 0 : 1]; // 近い側
    return other->tab;
}

int SplitTree::toward(int tab, Side side) const
{
    const QRectF from = area(tab);
    int best = 0;
    double most = 1e-6; // 接している長さ
    double near = 1e-6; // 境目は、ぴったり重なる
    for (int other : tabs()) {
        if (other == tab)
            continue;
        const QRectF to = area(other);
        const double gap = side == Left ? from.left() - to.right()
            : side == Right             ? to.left() - from.right()
            : side == Above             ? from.top() - to.bottom()
                                        : to.top() - from.bottom();
        const double touch = side == Left || side == Right
            ? std::min(from.bottom(), to.bottom()) - std::max(from.top(), to.top())
            : std::min(from.right(), to.right()) - std::max(from.left(), to.left());
        if (std::abs(gap) <= near && touch > most) {
            most = touch;
            best = other;
        }
    }
    return best;
}

QJsonValue SplitTree::write(const Node &node, const std::function<int(int)> &name)
{
    if (node.two.empty())
        return name(node.tab);
    return QJsonObject{{QStringLiteral("down"), node.down},
                       {QStringLiteral("part"), node.part},
                       {QStringLiteral("two"), QJsonArray{write(node.two[0], name), write(node.two[1], name)}}};
}

QJsonValue SplitTree::toJson(const std::function<int(int)> &name) const
{
    return write(m_root, name);
}

SplitTree::Node SplitTree::read(const QJsonValue &json, const std::function<int(int)> &tab, int depth)
{
    Node node;
    if (json.isDouble()) {
        node.tab = tab(json.toInt());
        return node;
    }
    const QJsonObject all = json.toObject();
    const QJsonArray two = all.value(QLatin1String("two")).toArray();
    if (two.size() != 2 || depth > 16)
        return node;
    Node first = read(two[0], tab, depth + 1);
    Node second = read(two[1], tab, depth + 1);
    // 無くなったタブの所は、となりで埋める
    if (first.two.empty() && first.tab == 0)
        return second;
    if (second.two.empty() && second.tab == 0)
        return first;
    node.down = all.value(QLatin1String("down")).toBool();
    node.part = std::clamp(all.value(QLatin1String("part")).toDouble(0.5), least, 1 - least);
    node.two = {std::move(first), std::move(second)};
    return node;
}

SplitTree SplitTree::fromJson(const QJsonValue &json, const std::function<int(int)> &tab)
{
    SplitTree tree;
    tree.m_root = read(json, tab, 0);
    return tree;
}
