#include "prompt/promptgraphmodel.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

namespace
{
constexpr int kNodeWidth = 178;
constexpr int kNodeHeight = 64;
constexpr int kLeftMargin = 28;
constexpr int kTopMargin = 28;
constexpr int kHorizontalSpacing = 232;
constexpr int kVerticalSpacing = 84;
constexpr int kRightMargin = 72;
constexpr int kBottomMargin = 72;
constexpr double kPi = 3.14159265358979323846;

QString normalizeTagName(QString tag)
{
    tag = tag.trimmed();
    while (tag.startsWith(QLatin1Char('#'))) {
        tag.remove(0, 1);
        tag = tag.trimmed();
    }
    return tag.simplified();
}

QString normalizedTagKey(const QString &tag)
{
    return normalizeTagName(tag).toCaseFolded();
}

QString tagsDisplay(const QString &tags)
{
    const QStringList pieces = tags.split(',', Qt::SkipEmptyParts);
    QStringList normalized;
    for (const QString &piece : pieces) {
        const QString trimmed = piece.trimmed();
        if (!trimmed.isEmpty()) {
            normalized.push_back(trimmed.startsWith('#') ? trimmed : QStringLiteral("#%1").arg(trimmed));
        }
        if (normalized.size() == 2) {
            break;
        }
    }
    return normalized.join(QStringLiteral(" "));
}

QStringList searchTokens(const QString &search_text)
{
    const QString normalized = search_text.simplified().toCaseFolded();
    QStringList tokens;
    const QStringList pieces = normalized.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    tokens.reserve(pieces.size());
    for (QString token : pieces) {
        token = token.trimmed();
        while (token.startsWith(QLatin1Char('#'))) {
            token.remove(0, 1);
        }
        if (!token.isEmpty()) {
            tokens.push_back(token);
        }
    }
    return tokens;
}

QString searchableTextForNode(const PromptNode &node)
{
    QStringList parts;
    parts.reserve(8);
    parts << node.title << node.effectiveBody() << node.effectiveDescription() << node.effectiveTags()
          << node.link_target_title << node.link_target_id;

    const QStringList tag_pieces = node.effectiveTags().split(',', Qt::SkipEmptyParts);
    for (const QString &tag_piece : tag_pieces) {
        const QString tag = tag_piece.trimmed();
        if (!tag.isEmpty()) {
            parts << tag;
            parts << QStringLiteral("#%1").arg(tag.startsWith(QLatin1Char('#')) ? tag.mid(1) : tag);
        }
    }

    return parts.join(QLatin1Char(' ')).toCaseFolded();
}

bool nodeMatchesSearchTokens(const PromptNode &node, const QStringList &tokens)
{
    if (tokens.isEmpty()) {
        return false;
    }

    const QString haystack = searchableTextForNode(node);
    for (const QString &token : tokens) {
        if (!haystack.contains(token)) {
            return false;
        }
    }
    return true;
}

QSet<QString> idSetFromList(const QStringList &ids)
{
    QSet<QString> set;
    set.reserve(ids.size());
    for (const QString &id : ids) {
        const QString trimmed = id.trimmed();
        if (!trimmed.isEmpty()) {
            set.insert(trimmed);
        }
    }
    return set;
}

struct LayoutMetrics
{
    int width_units = 1;
    int height_slots = 1;
    int min_slot = 0;
    int max_slot = 0;
};

struct LayoutBranchGroup
{
    QVector<PromptNode> children;
    int width_units = 1;
    int height_slots = 1;
    int min_slot = 0;
    int max_slot = 0;
};

struct RootLayoutEntry
{
    PromptNode node;
    LayoutMetrics metrics;
    int area = 1;
};

struct RootLayoutRow
{
    QVector<RootLayoutEntry> roots;
    int used_width_units = 0;
    int height_slots = 1;
};

int ceilDivide(int numerator, int denominator)
{
    if (denominator <= 0) {
        return numerator;
    }
    return (numerator + denominator - 1) / denominator;
}

int branchGroupCount(int child_count)
{
    if (child_count <= 5) {
        return 1;
    }
    if (child_count <= 10) {
        return 2;
    }
    if (child_count <= 18) {
        return 3;
    }

    const int columns = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(child_count))));
    return std::max(1, std::min(child_count, columns));
}

int centerOutSlotOffset(int index)
{
    if (index <= 0) {
        return 0;
    }

    const int magnitude = (index + 1) / 2;
    const int sign = (index % 2) == 1 ? -1 : 1;
    return sign * magnitude;
}

int branchGroupCenterOffsetSlots(int index, int group_count)
{
    if (group_count <= 1) {
        return 0;
    }

    // Use a center-out ordering so large sibling sets look like branches
    // growing around the parent instead of a top-to-bottom list.
    return centerOutSlotOffset(index);
}

int branchSiblingGapSlots(const LayoutMetrics &child_metrics)
{
    // Leaf-heavy prompt libraries should stay compact. Reserve an empty lane
    // only when a child owns a visible subtree that needs breathing room.
    return child_metrics.height_slots > 1 ? 1 : 0;
}

QVector<QVector<PromptNode>> splitChildrenIntoBranchGroups(const QVector<PromptNode> &children)
{
    QVector<QVector<PromptNode>> groups;
    const int child_count = children.size();
    if (child_count == 0) {
        return groups;
    }

    const int group_count = branchGroupCount(child_count);
    const int rows_per_group = ceilDivide(child_count, group_count);
    groups.reserve(group_count);
    for (int group = 0; group < group_count; ++group) {
        QVector<PromptNode> group_children;
        const int begin = group * rows_per_group;
        const int end = std::min(child_count, begin + rows_per_group);
        group_children.reserve(std::max(0, end - begin));
        for (int index = begin; index < end; ++index) {
            group_children.push_back(children.at(index));
        }
        if (!group_children.isEmpty()) {
            groups.push_back(group_children);
        }
    }
    return groups;
}

LayoutMetrics metricsForNode(const PromptNode &node,
                             const QHash<QString, QVector<PromptNode>> &children_by_parent,
                             QHash<QString, LayoutMetrics> &metrics_cache,
                             QSet<QString> &visiting);

LayoutBranchGroup metricsForBranchGroup(const QVector<PromptNode> &children,
                                        const QHash<QString, QVector<PromptNode>> &children_by_parent,
                                        QHash<QString, LayoutMetrics> &metrics_cache,
                                        QSet<QString> &visiting)
{
    LayoutBranchGroup group;
    group.children = children;
    group.width_units = 1;
    group.height_slots = 0;

    for (const PromptNode &child : children) {
        const LayoutMetrics child_metrics = metricsForNode(child, children_by_parent, metrics_cache, visiting);
        group.width_units = std::max(group.width_units, child_metrics.width_units);
        if (group.height_slots > 0) {
            group.height_slots += branchSiblingGapSlots(child_metrics);
        }
        group.height_slots += child_metrics.height_slots;
    }

    group.height_slots = std::max(1, group.height_slots);
    group.min_slot = -group.height_slots / 2;
    group.max_slot = group.min_slot + group.height_slots - 1;
    return group;
}

LayoutMetrics metricsForNode(const PromptNode &node,
                             const QHash<QString, QVector<PromptNode>> &children_by_parent,
                             QHash<QString, LayoutMetrics> &metrics_cache,
                             QSet<QString> &visiting)
{
    const auto cached = metrics_cache.constFind(node.id);
    if (cached != metrics_cache.constEnd()) {
        return *cached;
    }
    if (visiting.contains(node.id)) {
        return LayoutMetrics{};
    }

    visiting.insert(node.id);
    LayoutMetrics metrics;
    metrics.min_slot = 0;
    metrics.max_slot = 0;

    const QVector<PromptNode> children = children_by_parent.value(node.id);
    if (!children.isEmpty()) {
        int x_offset_units = 1;
        const QVector<QVector<PromptNode>> branch_groups = splitChildrenIntoBranchGroups(children);
        for (int group_index = 0; group_index < branch_groups.size(); ++group_index) {
            const QVector<PromptNode> &group_children = branch_groups.at(group_index);
            const LayoutBranchGroup group = metricsForBranchGroup(group_children, children_by_parent, metrics_cache, visiting);
            const int group_center_offset = branchGroupCenterOffsetSlots(group_index, branch_groups.size());
            metrics.min_slot = std::min(metrics.min_slot, group_center_offset + group.min_slot);
            metrics.max_slot = std::max(metrics.max_slot, group_center_offset + group.max_slot);
            x_offset_units += group.width_units;
        }
        metrics.width_units = std::max(1, x_offset_units);
    }

    metrics.height_slots = std::max(1, metrics.max_slot - metrics.min_slot + 1);
    visiting.remove(node.id);
    metrics_cache.insert(node.id, metrics);
    return metrics;
}

void layoutNode(const PromptNode &node,
                int origin_x,
                int center_y,
                const QHash<QString, QVector<PromptNode>> &children_by_parent,
                QHash<QString, LayoutMetrics> &metrics_cache,
                QSet<QString> &visiting,
                QHash<QString, QPoint> &positions)
{
    if (positions.contains(node.id) || visiting.contains(node.id)) {
        return;
    }

    visiting.insert(node.id);
    positions.insert(node.id, QPoint(origin_x, center_y));

    const QVector<PromptNode> children = children_by_parent.value(node.id);
    if (!children.isEmpty()) {
        const QVector<QVector<PromptNode>> branch_groups = splitChildrenIntoBranchGroups(children);
        int x_offset_units = 1;
        for (int group_index = 0; group_index < branch_groups.size(); ++group_index) {
            const QVector<PromptNode> &group_children = branch_groups.at(group_index);
            QSet<QString> group_metrics_visiting;
            const LayoutBranchGroup group = metricsForBranchGroup(group_children,
                                                                  children_by_parent,
                                                                  metrics_cache,
                                                                  group_metrics_visiting);
            const int group_center_offset = branchGroupCenterOffsetSlots(group_index, branch_groups.size());
            const int group_center_y = center_y + group_center_offset * kVerticalSpacing;
            int cursor_slot = group.min_slot;
            for (const PromptNode &child : group.children) {
                QSet<QString> child_metrics_visiting;
                const LayoutMetrics child_metrics = metricsForNode(child,
                                                                   children_by_parent,
                                                                   metrics_cache,
                                                                   child_metrics_visiting);
                const int child_center_y = group_center_y + (cursor_slot - child_metrics.min_slot) * kVerticalSpacing;
                layoutNode(child,
                           origin_x + x_offset_units * kHorizontalSpacing,
                           child_center_y,
                           children_by_parent,
                           metrics_cache,
                           visiting,
                           positions);
                cursor_slot += child_metrics.height_slots + branchSiblingGapSlots(child_metrics);
            }
            x_offset_units += group.width_units;
        }
    }

    visiting.remove(node.id);
}

QHash<QString, QPoint> autoLayoutPositions(const QVector<PromptNode> &nodes,
                                           const QHash<QString, QVector<PromptNode>> &children_by_parent)
{
    QHash<QString, QPoint> positions;
    if (nodes.isEmpty()) {
        return positions;
    }

    QHash<QString, PromptNode> nodes_by_id;
    nodes_by_id.reserve(nodes.size());
    for (const PromptNode &node : nodes) {
        nodes_by_id.insert(node.id, node);
    }

    QVector<PromptNode> roots = children_by_parent.value(QString());
    for (const PromptNode &node : nodes) {
        if (!node.parent_id.isEmpty() && !nodes_by_id.contains(node.parent_id)) {
            roots.push_back(node);
        }
    }
    if (roots.isEmpty()) {
        roots = nodes;
    }
    QSet<QString> seen_root_ids;
    QVector<PromptNode> unique_roots;
    unique_roots.reserve(roots.size());
    for (const PromptNode &root : roots) {
        if (seen_root_ids.contains(root.id)) {
            continue;
        }
        seen_root_ids.insert(root.id);
        unique_roots.push_back(root);
    }
    roots = unique_roots;

    QHash<QString, LayoutMetrics> metrics_cache;
    int total_area = 0;
    int max_width_units = 1;
    QVector<RootLayoutEntry> root_entries;
    root_entries.reserve(roots.size());
    for (const PromptNode &root : roots) {
        QSet<QString> visiting;
        const LayoutMetrics metrics = metricsForNode(root, children_by_parent, metrics_cache, visiting);
        const int area = metrics.width_units * metrics.height_slots;
        total_area += area;
        max_width_units = std::max(max_width_units, metrics.width_units);
        root_entries.push_back(RootLayoutEntry{root, metrics, area});
    }

    std::sort(root_entries.begin(), root_entries.end(), [](const RootLayoutEntry &left, const RootLayoutEntry &right) {
        if (left.area != right.area) {
            return left.area > right.area;
        }
        if (left.metrics.width_units != right.metrics.width_units) {
            return left.metrics.width_units > right.metrics.width_units;
        }
        if (left.metrics.height_slots != right.metrics.height_slots) {
            return left.metrics.height_slots > right.metrics.height_slots;
        }
        if (left.node.sort_order != right.node.sort_order) {
            return left.node.sort_order < right.node.sort_order;
        }
        return left.node.id < right.node.id;
    });

    const int target_width_units = std::max(max_width_units,
                                            std::max(7,
                                                     static_cast<int>(std::ceil(std::sqrt(static_cast<double>(std::max(1, total_area)) * 2.0)))));

    QVector<RootLayoutRow> rows;
    for (const RootLayoutEntry &entry : root_entries) {
        const int node_width_units = entry.metrics.width_units;
        int best_row = -1;
        int best_leftover = std::numeric_limits<int>::max();
        int best_height_growth = std::numeric_limits<int>::max();

        for (int row_index = 0; row_index < rows.size(); ++row_index) {
            const RootLayoutRow &row = rows.at(row_index);
            const int gap = row.roots.isEmpty() ? 0 : 1;
            const int required_width = row.used_width_units + gap + node_width_units;
            if (required_width > target_width_units) {
                continue;
            }

            const int leftover = target_width_units - required_width;
            const int height_growth = std::max(0, entry.metrics.height_slots - row.height_slots);
            if (leftover < best_leftover || (leftover == best_leftover && height_growth < best_height_growth)) {
                best_row = row_index;
                best_leftover = leftover;
                best_height_growth = height_growth;
            }
        }

        if (best_row < 0) {
            RootLayoutRow new_row;
            new_row.roots.push_back(entry);
            new_row.used_width_units = node_width_units;
            new_row.height_slots = std::max(1, entry.metrics.height_slots);
            rows.push_back(new_row);
            continue;
        }

        RootLayoutRow &row = rows[best_row];
        row.used_width_units += (row.roots.isEmpty() ? 0 : 1) + node_width_units;
        row.height_slots = std::max(row.height_slots, entry.metrics.height_slots);
        row.roots.push_back(entry);
    }

    int cursor_y_slots = 0;
    QSet<QString> layout_visiting;

    for (const RootLayoutRow &row : rows) {
        int cursor_x_units = 0;
        for (const RootLayoutEntry &entry : row.roots) {
            if (positions.contains(entry.node.id)) {
                continue;
            }
            layoutNode(entry.node,
                       kLeftMargin + cursor_x_units * kHorizontalSpacing,
                       kTopMargin + (cursor_y_slots - entry.metrics.min_slot) * kVerticalSpacing,
                       children_by_parent,
                       metrics_cache,
                       layout_visiting,
                       positions);
            cursor_x_units += entry.metrics.width_units + 1;
        }
        cursor_y_slots += row.height_slots + 3;
    }

    // Defensive fallback for cyclic or otherwise malformed legacy data: keep
    // every node on the canvas instead of losing it from the overview.
    int fallback_x_units = 0;
    for (const PromptNode &node : nodes) {
        if (!positions.contains(node.id)) {
            QSet<QString> visiting;
            const LayoutMetrics metrics = metricsForNode(node, children_by_parent, metrics_cache, visiting);
            layoutNode(node,
                       kLeftMargin + fallback_x_units * kHorizontalSpacing,
                       kTopMargin + (cursor_y_slots - metrics.min_slot) * kVerticalSpacing,
                       children_by_parent,
                       metrics_cache,
                       layout_visiting,
                       positions);
            fallback_x_units += metrics.width_units + 1;
        }
    }

    return positions;
}

QHash<QString, QPoint> gridLayoutPositions(const QVector<PromptNode> &nodes,
                                           const QHash<QString, QVector<PromptNode>> &children_by_parent)
{
    QHash<QString, QPoint> positions;
    if (nodes.isEmpty()) {
        return positions;
    }

    QVector<PromptNode> roots = children_by_parent.value(QString());
    QSet<QString> root_ids;
    for (const PromptNode &root : roots) {
        root_ids.insert(root.id);
    }

    QVector<PromptNode> non_roots;
    non_roots.reserve(nodes.size());
    for (const PromptNode &node : nodes) {
        if (!root_ids.contains(node.id)) {
            non_roots.push_back(node);
        }
    }

    QVector<PromptNode> ordered_roots = roots;
    QVector<PromptNode> ordered_non_roots = non_roots;
    auto by_order = [](const PromptNode &left, const PromptNode &right) {
        if (left.sort_order != right.sort_order) {
            return left.sort_order < right.sort_order;
        }
        if (left.title != right.title) {
            return QString::localeAwareCompare(left.title, right.title) < 0;
        }
        return left.id < right.id;
    };
    std::sort(ordered_roots.begin(), ordered_roots.end(), by_order);
    std::sort(ordered_non_roots.begin(), ordered_non_roots.end(), by_order);

    const int root_column_x = kLeftMargin;
    for (int i = 0; i < ordered_roots.size(); ++i) {
        positions.insert(ordered_roots.at(i).id,
                         QPoint(root_column_x,
                                kTopMargin + i * (kVerticalSpacing + 10)));
    }

    QVector<PromptNode> ordered = ordered_non_roots;
    std::sort(ordered.begin(), ordered.end(), [](const PromptNode &left, const PromptNode &right) {
        if (left.sort_order != right.sort_order) {
            return left.sort_order < right.sort_order;
        }
        if (left.title != right.title) {
            return QString::localeAwareCompare(left.title, right.title) < 0;
        }
        return left.id < right.id;
    });

    const int ordered_count = std::max(1, static_cast<int>(ordered.size()));
    const int columns = std::max(3, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(ordered_count) * 1.2))));
    const int base_x = kLeftMargin + kHorizontalSpacing;
    for (int index = 0; index < ordered.size(); ++index) {
        const int row = index / columns;
        const int column = index % columns;
        positions.insert(ordered.at(index).id,
                         QPoint(base_x + column * kHorizontalSpacing,
                                kTopMargin + row * (kVerticalSpacing + 12)));
    }

    return positions;
}

QHash<QString, QPoint> layeredLayoutPositions(const QVector<PromptNode> &nodes,
                                              const QHash<QString, QVector<PromptNode>> &children_by_parent);

QHash<QString, QPoint> forceDirectedLayoutPositions(const QVector<PromptNode> &nodes,
                                                    const QHash<QString, QVector<PromptNode>> &children_by_parent)
{
    QHash<QString, QPoint> seeded = layeredLayoutPositions(nodes, children_by_parent);
    if (nodes.size() <= 2) {
        return seeded;
    }

    struct Vec2 {
        double x = 0.0;
        double y = 0.0;
    };

    QVector<QString> ids;
    ids.reserve(nodes.size());
    for (const PromptNode &node : nodes) {
        ids.push_back(node.id);
    }

    QHash<QString, int> index_by_id;
    for (int i = 0; i < ids.size(); ++i) {
        index_by_id.insert(ids.at(i), i);
    }

    QVector<Vec2> positions(ids.size());
    QVector<Vec2> velocity(ids.size());
    QVector<int> root_indices;
    const QVector<PromptNode> roots = children_by_parent.value(QString());
    QSet<QString> root_ids;
    for (const PromptNode &root : roots) {
        root_ids.insert(root.id);
    }
    for (int i = 0; i < ids.size(); ++i) {
        const QPoint p = seeded.value(ids.at(i), QPoint(kLeftMargin, kTopMargin));
        positions[i].x = p.x();
        positions[i].y = p.y();
        if (root_ids.contains(ids.at(i))) {
            root_indices.push_back(i);
        }
    }

    const double explore_center_x = 880.0;
    const double explore_center_y = 540.0;
    if (!root_indices.isEmpty()) {
        const double radius = std::max(70.0, 24.0 * root_indices.size());
        const double step = (2.0 * kPi) / static_cast<double>(root_indices.size());
        for (int i = 0; i < root_indices.size(); ++i) {
            const double angle = i * step;
            positions[root_indices.at(i)].x = explore_center_x + radius * std::cos(angle);
            positions[root_indices.at(i)].y = explore_center_y + radius * std::sin(angle);
        }
    }

    QVector<QPair<int, int>> springs;
    for (const PromptNode &node : nodes) {
        const QVector<PromptNode> children = children_by_parent.value(node.id);
        for (const PromptNode &child : children) {
            const auto source = index_by_id.constFind(node.id);
            const auto target = index_by_id.constFind(child.id);
            if (source != index_by_id.constEnd() && target != index_by_id.constEnd()) {
                springs.push_back({*source, *target});
            }
        }
    }

    const double repulsion = 46000.0;
    const double spring_strength = 0.003;
    const double spring_length = 235.0;
    const double damping = 0.83;
    const int node_count = static_cast<int>(nodes.size());
    const int iterations = std::min(90, 30 + node_count / 4);

    for (int iteration = 0; iteration < iterations; ++iteration) {
        QVector<Vec2> force(ids.size());

        for (int i = 0; i < positions.size(); ++i) {
            for (int j = i + 1; j < positions.size(); ++j) {
                const double dx = positions[j].x - positions[i].x;
                const double dy = positions[j].y - positions[i].y;
                const double dist2 = std::max(1.0, dx * dx + dy * dy);
                const double dist = std::sqrt(dist2);
                const double magnitude = repulsion / dist2;
                const double fx = magnitude * (dx / dist);
                const double fy = magnitude * (dy / dist);
                force[i].x -= fx;
                force[i].y -= fy;
                force[j].x += fx;
                force[j].y += fy;
            }
        }

        for (const QPair<int, int> &spring : springs) {
            const int source = spring.first;
            const int target = spring.second;
            const double dx = positions[target].x - positions[source].x;
            const double dy = positions[target].y - positions[source].y;
            const double dist = std::max(1.0, std::sqrt(dx * dx + dy * dy));
            const double delta = dist - spring_length;
            const double magnitude = spring_strength * delta;
            const double fx = magnitude * (dx / dist);
            const double fy = magnitude * (dy / dist);
            force[source].x += fx;
            force[source].y += fy;
            force[target].x -= fx;
            force[target].y -= fy;
        }

        for (const int root_index : root_indices) {
            const double dx = explore_center_x - positions[root_index].x;
            const double dy = explore_center_y - positions[root_index].y;
            force[root_index].x += dx * 0.0022;
            force[root_index].y += dy * 0.0022;
        }

        for (int i = 0; i < positions.size(); ++i) {
            velocity[i].x = (velocity[i].x + force[i].x) * damping;
            velocity[i].y = (velocity[i].y + force[i].y) * damping;
            positions[i].x = std::max(0.0, positions[i].x + velocity[i].x);
            positions[i].y = std::max(0.0, positions[i].y + velocity[i].y);
        }
    }

    QHash<QString, QPoint> result;
    for (int i = 0; i < ids.size(); ++i) {
        result.insert(ids.at(i), QPoint(static_cast<int>(std::round(positions[i].x)),
                                        static_cast<int>(std::round(positions[i].y))));
    }
    return result;
}

QHash<QString, QPoint> layeredLayoutPositions(const QVector<PromptNode> &nodes,
                                              const QHash<QString, QVector<PromptNode>> &children_by_parent)
{
    QHash<QString, QPoint> positions;
    if (nodes.isEmpty()) {
        return positions;
    }

    QHash<QString, PromptNode> node_by_id;
    node_by_id.reserve(nodes.size());
    for (const PromptNode &node : nodes) {
        node_by_id.insert(node.id, node);
    }

    QHash<QString, int> depth_by_id;
    std::function<int(const QString &, QSet<QString> &)> depth_for = [&](const QString &id, QSet<QString> &visiting) -> int {
        const auto cached = depth_by_id.constFind(id);
        if (cached != depth_by_id.constEnd()) {
            return *cached;
        }
        if (visiting.contains(id)) {
            depth_by_id.insert(id, 0);
            return 0;
        }
        visiting.insert(id);
        const PromptNode node = node_by_id.value(id);
        int depth = 0;
        if (!node.parent_id.isEmpty() && node_by_id.contains(node.parent_id)) {
            depth = depth_for(node.parent_id, visiting) + 1;
        }
        depth_by_id.insert(id, depth);
        visiting.remove(id);
        return depth;
    };

    int max_depth = 0;
    for (const PromptNode &node : nodes) {
        QSet<QString> visiting;
        const int depth = depth_for(node.id, visiting);
        max_depth = std::max(max_depth, depth);
    }

    QVector<QVector<PromptNode>> layers(max_depth + 1);
    for (const PromptNode &node : nodes) {
        layers[depth_by_id.value(node.id, 0)].push_back(node);
    }

    auto node_order = [](const PromptNode &left, const PromptNode &right) {
        if (left.sort_order != right.sort_order) {
            return left.sort_order < right.sort_order;
        }
        if (left.title != right.title) {
            return QString::localeAwareCompare(left.title, right.title) < 0;
        }
        return left.id < right.id;
    };

    for (QVector<PromptNode> &layer : layers) {
        std::sort(layer.begin(), layer.end(), node_order);
    }

    QHash<QString, int> order_index_by_id;
    for (int depth = 1; depth < layers.size(); ++depth) {
        order_index_by_id.clear();
        const QVector<PromptNode> &prev = layers.at(depth - 1);
        for (int i = 0; i < prev.size(); ++i) {
            order_index_by_id.insert(prev.at(i).id, i);
        }

        std::stable_sort(layers[depth].begin(), layers[depth].end(), [&](const PromptNode &left, const PromptNode &right) {
            const int left_parent_order = order_index_by_id.value(left.parent_id, std::numeric_limits<int>::max() / 2);
            const int right_parent_order = order_index_by_id.value(right.parent_id, std::numeric_limits<int>::max() / 2);
            if (left_parent_order != right_parent_order) {
                return left_parent_order < right_parent_order;
            }
            return node_order(left, right);
        });
    }

    int max_layer_size = 1;
    for (const QVector<PromptNode> &layer : layers) {
        max_layer_size = std::max(max_layer_size, static_cast<int>(layer.size()));
    }

    const double center_x = static_cast<double>(kLeftMargin) + max_layer_size * kHorizontalSpacing * 0.5;
    for (int depth = 0; depth < layers.size(); ++depth) {
        const QVector<PromptNode> &layer = layers.at(depth);
        if (layer.isEmpty()) {
            continue;
        }
        const double span = (layer.size() - 1) * kHorizontalSpacing;
        const double left = center_x - span * 0.5;
        for (int i = 0; i < layer.size(); ++i) {
            const int x = static_cast<int>(std::round(left + i * kHorizontalSpacing));
            const int y = kTopMargin + static_cast<int>(std::round(depth * (kVerticalSpacing * 1.1)));
            positions.insert(layer.at(i).id, QPoint(std::max(0, x), std::max(0, y)));
        }
    }

    return positions;
}
} // namespace

PromptGraphModel::PromptGraphModel(QObject *parent)
    : QAbstractListModel(parent)
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("overviewWorkspaces"));
    workspace_names_ = settings.childGroups();
    workspace_names_.sort();
    settings.endGroup();
}

int PromptGraphModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return map_items_.size();
}

QVariant PromptGraphModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= map_items_.size()) {
        return QVariant();
    }

    const MapItem &item = map_items_.at(index.row());
    switch (role) {
    case NodeIdRole:
        return item.node.id;
    case ParentIdRole:
        return item.node.parent_id;
    case TitleRole:
        return item.node.title;
    case BodyRole:
        return item.node.effectiveBody();
    case DescriptionRole:
        return item.node.effectiveDescription();
    case TagsRole:
        return item.node.effectiveTags();
    case TagsDisplayRole:
        return tagsDisplay(item.node.effectiveTags());
    case DepthRole:
        return item.depth;
    case NodeXRole:
        return item.x;
    case NodeYRole:
        return item.y;
    case IsSelectedRole:
        return item.node.id == selected_prompt_id_;
    case ChildCountRole:
        return item.child_count;
    case IsCollapsedRole:
        return item.collapsed;
    case MatchesSearchRole:
        return matchesSearch(item.node);
    case OutlineVisibleRole:
        return item.outline_visible;
    case IsLinkedRole:
        return item.node.isLinked();
    case LinkTargetIdRole:
        return item.node.link_target_id;
    case LinkTargetTitleRole:
        return item.node.link_target_title;
    case LinkBrokenRole:
        return item.node.hasBrokenLink();
    case IsLockedRole:
        return locked_ids_.contains(item.node.id);
    case IsHiddenRole:
        return hidden_ids_.contains(item.node.id);
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> PromptGraphModel::roleNames() const
{
    return {
        {NodeIdRole, "nodeId"},
        {ParentIdRole, "parentId"},
        {TitleRole, "title"},
        {BodyRole, "body"},
        {DescriptionRole, "description"},
        {TagsRole, "tags"},
        {TagsDisplayRole, "tagsDisplay"},
        {DepthRole, "depth"},
        {NodeXRole, "nodeX"},
        {NodeYRole, "nodeY"},
        {IsSelectedRole, "isSelected"},
        {ChildCountRole, "childCount"},
        {IsCollapsedRole, "isCollapsed"},
        {MatchesSearchRole, "matchesSearch"},
        {OutlineVisibleRole, "outlineVisible"},
        {IsLinkedRole, "isLinked"},
        {LinkTargetIdRole, "linkTargetId"},
        {LinkTargetTitleRole, "linkTargetTitle"},
        {LinkBrokenRole, "linkBroken"},
        {IsLockedRole, "isLocked"},
        {IsHiddenRole, "isHidden"},
    };
}

void PromptGraphModel::setNodes(const QVector<PromptNode> &nodes)
{
    beginResetModel();
    nodes_ = nodes;
    nodes_by_id_.clear();
    for (const PromptNode &node : nodes_) {
        nodes_by_id_.insert(node.id, node);
    }
    for (auto iter = locked_ids_.begin(); iter != locked_ids_.end();) {
        if (!nodes_by_id_.contains(*iter)) {
            iter = locked_ids_.erase(iter);
        } else {
            ++iter;
        }
    }
    for (auto iter = hidden_ids_.begin(); iter != hidden_ids_.end();) {
        if (!nodes_by_id_.contains(*iter)) {
            iter = hidden_ids_.erase(iter);
        } else {
            ++iter;
        }
    }

    if (!selected_prompt_id_.isEmpty() && !nodes_by_id_.contains(selected_prompt_id_)) {
        selected_prompt_id_.clear();
        Q_EMIT selectedPromptIdChanged();
    }

    rebuildStaticGraphCache();
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
    Q_EMIT searchResultsChanged();
}

QVector<PromptNode> PromptGraphModel::nodes() const
{
    return nodes_;
}

std::optional<PromptNode> PromptGraphModel::nodeById(const QString &id) const
{
    const auto iter = nodes_by_id_.constFind(id);
    if (iter == nodes_by_id_.constEnd()) {
        return std::nullopt;
    }
    return *iter;
}

std::optional<PromptNode> PromptGraphModel::firstVisibleNode() const
{
    if (map_items_.isEmpty()) {
        return std::nullopt;
    }
    return map_items_.first().node;
}

QString PromptGraphModel::selectedPromptId() const
{
    return selected_prompt_id_;
}

void PromptGraphModel::selectPrompt(const QString &id)
{
    if (!id.isEmpty() && rowForId(id) < 0 && nodes_by_id_.contains(id)) {
        bool changed = false;
        QString ancestor_id = nodes_by_id_.value(id).parent_id;
        while (!ancestor_id.isEmpty() && nodes_by_id_.contains(ancestor_id)) {
            if (collapsed_ids_.remove(ancestor_id) > 0) {
                changed = true;
            }
            ancestor_id = nodes_by_id_.value(ancestor_id).parent_id;
        }
        if (changed) {
            beginResetModel();
            rebuildMapItems();
            endResetModel();
            Q_EMIT mapGeometryChanged();
            Q_EMIT visiblePromptCountChanged();
        }
    }

    if (selected_prompt_id_ == id) {
        return;
    }

    const int old_row = rowForId(selected_prompt_id_);
    const int old_search_result_index = current_search_result_index_;
    selected_prompt_id_ = id;
    const int new_row = rowForId(selected_prompt_id_);
    updateCurrentSearchResultIndex();

    if (old_row >= 0) {
        const QModelIndex old_index = index(old_row, 0);
        Q_EMIT dataChanged(old_index, old_index, {IsSelectedRole});
    }
    if (new_row >= 0) {
        const QModelIndex new_index = index(new_row, 0);
        Q_EMIT dataChanged(new_index, new_index, {IsSelectedRole});
    }
    Q_EMIT selectedPromptIdChanged();
    if (old_search_result_index != current_search_result_index_) {
        Q_EMIT searchResultsChanged();
    }
}

int PromptGraphModel::contentWidth() const
{
    return content_width_;
}

int PromptGraphModel::contentHeight() const
{
    return content_height_;
}

QString PromptGraphModel::searchText() const
{
    return search_text_;
}

void PromptGraphModel::setSearchText(const QString &search_text)
{
    const QString normalized = search_text.simplified();
    if (search_text_ == normalized && !external_search_match_ids_.has_value()) {
        return;
    }

    beginResetModel();
    search_text_ = normalized;
    external_search_match_ids_.reset();
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT searchTextChanged();
    Q_EMIT filterChanged();
    Q_EMIT searchResultsChanged();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
}

void PromptGraphModel::setSearchTextWithExternalMatches(const QString &search_text, const QStringList &match_ids)
{
    const QString normalized = search_text.simplified();
    const std::optional<QSet<QString>> new_match_ids = normalized.isEmpty()
        ? std::optional<QSet<QString>>()
        : std::optional<QSet<QString>>(idSetFromList(match_ids));
    if (search_text_ == normalized && external_search_match_ids_ == new_match_ids) {
        return;
    }

    beginResetModel();
    search_text_ = normalized;
    external_search_match_ids_ = new_match_ids;
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT searchTextChanged();
    Q_EMIT filterChanged();
    Q_EMIT searchResultsChanged();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
}

void PromptGraphModel::clearExternalSearchMatches()
{
    if (!external_search_match_ids_.has_value()) {
        return;
    }

    beginResetModel();
    external_search_match_ids_.reset();
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT filterChanged();
    Q_EMIT searchResultsChanged();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
}

int PromptGraphModel::searchMode() const
{
    return search_mode_;
}

void PromptGraphModel::setSearchMode(int search_mode)
{
    const int normalized = (search_mode >= SearchMatchesOnly && search_mode <= SearchMatchingSubtrees)
        ? search_mode
        : SearchMatchesWithAncestors;
    if (search_mode_ == normalized) {
        return;
    }

    beginResetModel();
    search_mode_ = normalized;
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT searchModeChanged();
    Q_EMIT searchResultsChanged();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
}

bool PromptGraphModel::hasActiveSearch() const
{
    return !search_text_.isEmpty();
}

QString PromptGraphModel::tagFilter() const
{
    return tag_filter_;
}

void PromptGraphModel::setTagFilter(const QString &tag_filter)
{
    const QString normalized = normalizeTagName(tag_filter);
    const QString key = normalized.toCaseFolded();
    if (tag_filter_ == normalized && tag_filter_key_ == key) {
        return;
    }

    beginResetModel();
    tag_filter_ = normalized;
    tag_filter_key_ = key;
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT tagFilterChanged();
    Q_EMIT filterChanged();
    Q_EMIT searchResultsChanged();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
}

bool PromptGraphModel::hasActiveTagFilter() const
{
    return !tag_filter_key_.isEmpty();
}

bool PromptGraphModel::hasActiveFilter() const
{
    return hasActiveSearch() || hasActiveTagFilter() || !map_filter_query_.isEmpty();
}

int PromptGraphModel::visiblePromptCount() const
{
    return map_items_.size();
}

int PromptGraphModel::searchResultCount() const
{
    return search_result_ids_.size();
}

int PromptGraphModel::currentSearchResultIndex() const
{
    return current_search_result_index_;
}

QString PromptGraphModel::currentSearchResultId() const
{
    if (current_search_result_index_ < 0 || current_search_result_index_ >= search_result_ids_.size()) {
        return QString();
    }
    return search_result_ids_.at(current_search_result_index_);
}

int PromptGraphModel::layoutMode() const
{
    return layout_mode_;
}

void PromptGraphModel::setLayoutMode(int layout_mode)
{
    int normalized = LayoutHierarchical;
    switch (layout_mode) {
    case 0:
        normalized = LayoutForceDirected;
        break;
    case 2:
        normalized = LayoutGrid;
        break;
    case 3:
        normalized = LayoutHierarchical;
        break;
    case 1:
        // Legacy "Rings" mode: map to Explore.
        normalized = LayoutForceDirected;
        break;
    default:
        normalized = LayoutHierarchical;
        break;
    }
    if (layout_mode_ == normalized) {
        return;
    }

    layout_mode_ = normalized;
    beginResetModel();
    rebuildAutomaticPositionsForCurrentLayout();
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT layoutModeChanged();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
    Q_EMIT searchResultsChanged();
}

int PromptGraphModel::effectiveLayoutMode() const
{
    if (!performance_mode_ && nodes_.size() > layout_node_cap_ && layout_mode_ == LayoutForceDirected) {
        return LayoutHierarchical;
    }
    return layout_mode_;
}

bool PromptGraphModel::performanceMode() const
{
    return performance_mode_;
}

void PromptGraphModel::setPerformanceMode(bool enabled)
{
    if (performance_mode_ == enabled) {
        return;
    }

    performance_mode_ = enabled;
    beginResetModel();
    rebuildAutomaticPositionsForCurrentLayout();
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT performanceModeChanged();
    Q_EMIT layoutModeChanged();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
}

int PromptGraphModel::layoutNodeCap() const
{
    return layout_node_cap_;
}

void PromptGraphModel::setLayoutNodeCap(int node_cap)
{
    const int bounded = std::max(80, node_cap);
    if (layout_node_cap_ == bounded) {
        return;
    }
    layout_node_cap_ = bounded;
    beginResetModel();
    rebuildAutomaticPositionsForCurrentLayout();
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT layoutModeChanged();
    Q_EMIT mapGeometryChanged();
}

QString PromptGraphModel::mapFilterQuery() const
{
    return map_filter_query_;
}

void PromptGraphModel::setMapFilterQuery(const QString &query)
{
    const QString normalized = query.simplified();
    if (map_filter_query_ == normalized) {
        return;
    }

    beginResetModel();
    map_filter_query_ = normalized;
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT mapFilterQueryChanged();
    Q_EMIT filterChanged();
    Q_EMIT searchResultsChanged();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
}

QStringList PromptGraphModel::workspaceNames() const
{
    return workspace_names_;
}

void PromptGraphModel::toggleCollapsed(const QString &id)
{
    if (id.isEmpty()) {
        return;
    }

    if (collapsed_ids_.contains(id)) {
        collapsed_ids_.remove(id);
    } else {
        collapsed_ids_.insert(id);
    }

    const QHash<QString, QPoint> previous_positions = automatic_positions_;
    rebuildAutomaticPositionsForCurrentLayout();
    const QSet<QString> relayout_ids = subtreeIds(id);
    if (!relayout_ids.isEmpty()) {
        for (auto iter = automatic_positions_.begin(); iter != automatic_positions_.end(); ++iter) {
            if (relayout_ids.contains(iter.key())) {
                continue;
            }
            const auto old = previous_positions.constFind(iter.key());
            if (old != previous_positions.constEnd()) {
                iter.value() = *old;
            }
        }
    }

    rebuildMapItems();
    updateCurrentSearchResultIndex();

    if (!map_items_.isEmpty()) {
        Q_EMIT dataChanged(index(0, 0),
                           index(map_items_.size() - 1, 0),
                           {IsCollapsedRole, OutlineVisibleRole});
    }
    Q_EMIT searchResultsChanged();
}

void PromptGraphModel::toggleLockedNode(const QString &id)
{
    if (id.isEmpty() || !nodes_by_id_.contains(id)) {
        return;
    }

    if (locked_ids_.contains(id)) {
        locked_ids_.remove(id);
    } else {
        locked_ids_.insert(id);
    }

    const int row = rowForId(id);
    if (row >= 0 && row < map_items_.size()) {
        const MapItem &item = map_items_.at(row);
        for (PromptNode &node : nodes_) {
            if (node.id == id) {
                node.map_x = item.x;
                node.map_y = item.y;
                nodes_by_id_.insert(id, node);
                break;
            }
        }
        const QModelIndex model_index = index(row, 0);
        Q_EMIT dataChanged(model_index, model_index, {IsLockedRole});
    }
}

bool PromptGraphModel::isNodeLocked(const QString &id) const
{
    return !id.isEmpty() && locked_ids_.contains(id);
}

void PromptGraphModel::hideNode(const QString &id)
{
    hideNodes(QStringList{id});
}

void PromptGraphModel::hideNodes(const QStringList &ids)
{
    bool changed = false;
    for (const QString &id : ids) {
        if (!id.isEmpty() && nodes_by_id_.contains(id) && !hidden_ids_.contains(id)) {
            hidden_ids_.insert(id);
            changed = true;
        }
    }
    if (!changed) {
        return;
    }

    beginResetModel();
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
}

void PromptGraphModel::unhideNode(const QString &id)
{
    if (id.isEmpty() || hidden_ids_.remove(id) == 0) {
        return;
    }

    beginResetModel();
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
}

void PromptGraphModel::unhideAllNodes()
{
    if (hidden_ids_.isEmpty()) {
        return;
    }
    hidden_ids_.clear();

    beginResetModel();
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
}

QStringList PromptGraphModel::hiddenNodeIds() const
{
    QStringList ids = hidden_ids_.values();
    ids.sort();
    return ids;
}

QVariantList PromptGraphModel::visibleNodeItems(const QString &query) const
{
    QVariantList items;
    const QString normalized = query.simplified().toCaseFolded();
    for (const MapItem &item : map_items_) {
        const QString haystack = QStringLiteral("%1 %2 %3")
                                     .arg(item.node.title, item.node.id, item.node.effectiveTags())
                                     .toCaseFolded();
        if (!normalized.isEmpty() && !haystack.contains(normalized)) {
            continue;
        }
        QVariantMap row;
        row.insert(QStringLiteral("id"), item.node.id);
        row.insert(QStringLiteral("title"), item.node.title);
        row.insert(QStringLiteral("tags"), item.node.effectiveTags());
        row.insert(QStringLiteral("locked"), locked_ids_.contains(item.node.id));
        row.insert(QStringLiteral("linked"), item.node.isLinked());
        items.push_back(row);
    }
    return items;
}

QVariantList PromptGraphModel::hiddenNodeItems(const QString &query) const
{
    QVariantList items;
    const QString normalized = query.simplified().toCaseFolded();
    QStringList ids = hidden_ids_.values();
    ids.sort();
    for (const QString &id : ids) {
        const auto node = nodes_by_id_.constFind(id);
        if (node == nodes_by_id_.constEnd()) {
            continue;
        }
        const QString haystack = QStringLiteral("%1 %2 %3")
                                     .arg(node->title, node->id, node->effectiveTags())
                                     .toCaseFolded();
        if (!normalized.isEmpty() && !haystack.contains(normalized)) {
            continue;
        }
        QVariantMap row;
        row.insert(QStringLiteral("id"), node->id);
        row.insert(QStringLiteral("title"), node->title);
        row.insert(QStringLiteral("tags"), node->effectiveTags());
        row.insert(QStringLiteral("locked"), locked_ids_.contains(node->id));
        row.insert(QStringLiteral("linked"), node->isLinked());
        items.push_back(row);
    }
    return items;
}

void PromptGraphModel::moveNode(const QString &id, int x, int y)
{
    if (id.isEmpty()) {
        return;
    }

    const int row = rowForId(id);
    if (row < 0 || row >= map_items_.size()) {
        return;
    }

    MapItem &item = map_items_[row];
    const int bounded_x = std::max(0, x);
    const int bounded_y = std::max(0, y);
    if (item.x == bounded_x && item.y == bounded_y) {
        return;
    }

    item.x = bounded_x;
    item.y = bounded_y;

    for (PromptNode &node : nodes_) {
        if (node.id == id) {
            node.map_x = bounded_x;
            node.map_y = bounded_y;
            nodes_by_id_.insert(id, node);
            break;
        }
    }

    rebuildMapEdges();
    updateContentBounds();

    const QModelIndex changed_index = index(row, 0);
    Q_EMIT dataChanged(changed_index, changed_index, {NodeXRole, NodeYRole});
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
}


void PromptGraphModel::autoAlign()
{
    if (nodes_.isEmpty()) {
        return;
    }

    for (PromptNode &node : nodes_) {
        if (!locked_ids_.contains(node.id)) {
            node.map_x = -1;
            node.map_y = -1;
        }
        nodes_by_id_.insert(node.id, node);
    }

    rebuildAutomaticPositionsForCurrentLayout();
    rebuildMapItems();
    updateCurrentSearchResultIndex();

    if (!map_items_.isEmpty()) {
        Q_EMIT dataChanged(index(0, 0),
                           index(map_items_.size() - 1, 0),
                           {NodeXRole, NodeYRole, IsCollapsedRole, OutlineVisibleRole});
    }
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
    Q_EMIT searchResultsChanged();
}

void PromptGraphModel::setLayoutPreset(int preset)
{
    switch (preset) {
    case PresetExplore:
        setPerformanceMode(false);
        setLayoutMode(LayoutForceDirected);
        break;
    case PresetStructure:
        setPerformanceMode(false);
        setLayoutMode(LayoutHierarchical);
        break;
    case PresetOverview:
        setPerformanceMode(true);
        setLayoutMode(LayoutGrid);
        break;
    default:
        setLayoutMode(LayoutHierarchical);
        break;
    }
}

bool PromptGraphModel::saveWorkspace(const QString &name)
{
    const QString normalized = name.trimmed();
    if (normalized.isEmpty()) {
        return false;
    }

    QJsonObject workspace;
    workspace.insert(QStringLiteral("layoutMode"), layout_mode_);
    workspace.insert(QStringLiteral("performanceMode"), performance_mode_);
    workspace.insert(QStringLiteral("layoutNodeCap"), layout_node_cap_);
    workspace.insert(QStringLiteral("mapFilterQuery"), map_filter_query_);
    workspace.insert(QStringLiteral("searchText"), search_text_);
    workspace.insert(QStringLiteral("searchMode"), search_mode_);
    workspace.insert(QStringLiteral("tagFilter"), tag_filter_);

    QJsonArray locked;
    for (const QString &id : locked_ids_) {
        locked.push_back(id);
    }
    QJsonArray hidden;
    for (const QString &id : hidden_ids_) {
        hidden.push_back(id);
    }
    QJsonArray collapsed;
    for (const QString &id : collapsed_ids_) {
        collapsed.push_back(id);
    }
    workspace.insert(QStringLiteral("lockedIds"), locked);
    workspace.insert(QStringLiteral("hiddenIds"), hidden);
    workspace.insert(QStringLiteral("collapsedIds"), collapsed);

    QJsonArray positions;
    for (const PromptNode &node : nodes_) {
        if (node.map_x < 0 || node.map_y < 0) {
            continue;
        }
        QJsonObject row;
        row.insert(QStringLiteral("id"), node.id);
        row.insert(QStringLiteral("x"), node.map_x);
        row.insert(QStringLiteral("y"), node.map_y);
        positions.push_back(row);
    }
    workspace.insert(QStringLiteral("positions"), positions);

    QSettings settings;
    settings.beginGroup(QStringLiteral("overviewWorkspaces"));
    settings.setValue(normalized, QString::fromUtf8(QJsonDocument(workspace).toJson(QJsonDocument::Compact)));
    settings.endGroup();

    if (!workspace_names_.contains(normalized)) {
        workspace_names_.push_back(normalized);
        workspace_names_.sort();
        Q_EMIT workspaceNamesChanged();
    }
    return true;
}

bool PromptGraphModel::loadWorkspace(const QString &name)
{
    const QString normalized = name.trimmed();
    if (normalized.isEmpty()) {
        return false;
    }

    QSettings settings;
    settings.beginGroup(QStringLiteral("overviewWorkspaces"));
    const QString payload = settings.value(normalized).toString();
    settings.endGroup();
    if (payload.isEmpty()) {
        return false;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(payload.toUtf8());
    if (!doc.isObject()) {
        return false;
    }
    const QJsonObject workspace = doc.object();

    layout_mode_ = workspace.value(QStringLiteral("layoutMode")).toInt(LayoutHierarchical);
    performance_mode_ = workspace.value(QStringLiteral("performanceMode")).toBool(false);
    layout_node_cap_ = std::max(80, workspace.value(QStringLiteral("layoutNodeCap")).toInt(layout_node_cap_));
    map_filter_query_ = workspace.value(QStringLiteral("mapFilterQuery")).toString().simplified();
    search_text_ = workspace.value(QStringLiteral("searchText")).toString().simplified();
    search_mode_ = workspace.value(QStringLiteral("searchMode")).toInt(SearchMatchesWithAncestors);
    tag_filter_ = normalizeTagName(workspace.value(QStringLiteral("tagFilter")).toString());
    tag_filter_key_ = tag_filter_.toCaseFolded();

    locked_ids_.clear();
    hidden_ids_.clear();
    collapsed_ids_.clear();
    for (const QJsonValue &value : workspace.value(QStringLiteral("lockedIds")).toArray()) {
        const QString id = value.toString();
        if (nodes_by_id_.contains(id)) {
            locked_ids_.insert(id);
        }
    }
    for (const QJsonValue &value : workspace.value(QStringLiteral("hiddenIds")).toArray()) {
        const QString id = value.toString();
        if (nodes_by_id_.contains(id)) {
            hidden_ids_.insert(id);
        }
    }
    for (const QJsonValue &value : workspace.value(QStringLiteral("collapsedIds")).toArray()) {
        const QString id = value.toString();
        if (nodes_by_id_.contains(id)) {
            collapsed_ids_.insert(id);
        }
    }

    QHash<QString, QPoint> workspace_positions;
    for (const QJsonValue &row_value : workspace.value(QStringLiteral("positions")).toArray()) {
        if (!row_value.isObject()) {
            continue;
        }
        const QJsonObject row = row_value.toObject();
        const QString id = row.value(QStringLiteral("id")).toString();
        if (!nodes_by_id_.contains(id)) {
            continue;
        }
        workspace_positions.insert(id, QPoint(row.value(QStringLiteral("x")).toInt(-1),
                                              row.value(QStringLiteral("y")).toInt(-1)));
    }

    for (PromptNode &node : nodes_) {
        const auto position = workspace_positions.constFind(node.id);
        if (position != workspace_positions.constEnd()) {
            node.map_x = std::max(0, position->x());
            node.map_y = std::max(0, position->y());
            nodes_by_id_.insert(node.id, node);
        }
    }

    beginResetModel();
    rebuildAutomaticPositionsForCurrentLayout();
    rebuildMapItems();
    updateCurrentSearchResultIndex();
    endResetModel();
    Q_EMIT layoutModeChanged();
    Q_EMIT performanceModeChanged();
    Q_EMIT mapFilterQueryChanged();
    Q_EMIT searchTextChanged();
    Q_EMIT searchModeChanged();
    Q_EMIT tagFilterChanged();
    Q_EMIT filterChanged();
    Q_EMIT searchResultsChanged();
    Q_EMIT mapGeometryChanged();
    Q_EMIT visiblePromptCountChanged();
    return true;
}

bool PromptGraphModel::deleteWorkspace(const QString &name)
{
    const QString normalized = name.trimmed();
    if (normalized.isEmpty()) {
        return false;
    }
    QSettings settings;
    settings.beginGroup(QStringLiteral("overviewWorkspaces"));
    settings.remove(normalized);
    settings.endGroup();
    if (workspace_names_.removeAll(normalized) > 0) {
        Q_EMIT workspaceNamesChanged();
    }
    return true;
}

int PromptGraphModel::edgeCount() const
{
    return map_edges_.size();
}

QVariantMap PromptGraphModel::edgeAt(int index) const
{
    if (index < 0 || index >= map_edges_.size()) {
        return QVariantMap();
    }

    const MapEdge &edge = map_edges_.at(index);
    return {
        {QStringLiteral("sourceId"), edge.source_id},
        {QStringLiteral("targetId"), edge.target_id},
        {QStringLiteral("sourceX"), edge.source_x},
        {QStringLiteral("sourceY"), edge.source_y},
        {QStringLiteral("targetX"), edge.target_x},
        {QStringLiteral("targetY"), edge.target_y},
        {QStringLiteral("linkEdge"), edge.link_edge},
    };
}

QString PromptGraphModel::selectNextSearchResult()
{
    return selectAdjacentSearchResult(1);
}

QString PromptGraphModel::selectPreviousSearchResult()
{
    return selectAdjacentSearchResult(-1);
}

void PromptGraphModel::rebuildMapItems()
{
    rebuildSearchFilter();

    map_items_.clear();
    map_edges_.clear();
    search_result_ids_.clear();
    row_by_id_.clear();

    QSet<QString> visited;

    std::function<void(const PromptNode &, int, bool)> append_node = [&](const PromptNode &node, int depth, bool outline_visible) {
        if (visited.contains(node.id)) {
            return;
        }
        visited.insert(node.id);

        const bool include_by_search = (!hasActiveSearch() && !hasActiveTagFilter()) || search_visible_ids_.contains(node.id);
        const bool include_node = include_by_search && matchesMapFilter(node);
        const QVector<PromptNode> children = children_by_parent_.value(node.id);
        const bool collapsed = !hasActiveFilter() && collapsed_ids_.contains(node.id);

        if (include_node) {
            MapItem item;
            item.node = node;
            item.depth = depth;
            const QPoint default_position = automatic_positions_.value(node.id,
                                                                      QPoint(kLeftMargin + depth * kHorizontalSpacing,
                                                                             kTopMargin + map_items_.size() * kVerticalSpacing));
            item.x = node.map_x >= 0 ? node.map_x : default_position.x();
            item.y = node.map_y >= 0 ? node.map_y : default_position.y();
            item.child_count = children.size();
            item.collapsed = collapsed;
            item.outline_visible = outline_visible;
            map_items_.push_back(item);
            row_by_id_.insert(node.id, map_items_.size() - 1);
            if (exact_search_match_ids_.contains(node.id)) {
                search_result_ids_.push_back(node.id);
            }
        }

        const bool child_outline_visible = outline_visible && !collapsed;
        for (const PromptNode &child : children) {
            append_node(child, depth + 1, child_outline_visible);
        }
    };

    for (const PromptNode &root : root_nodes_) {
        append_node(root, 0, true);
    }

    // Defensive fallback: if old data contains orphaned nodes, keep them visible as roots
    // instead of silently losing them from the map.
    for (const PromptNode &node : nodes_) {
        if (!visited.contains(node.id)) {
            append_node(node, 0, true);
        }
    }

    rebuildMapEdges();
    updateContentBounds();
}

void PromptGraphModel::rebuildMapEdges()
{
    map_edges_.clear();

    for (const MapItem &item : map_items_) {
        const auto parent_row = row_by_id_.constFind(item.node.parent_id);
        if (item.node.parent_id.isEmpty() || parent_row == row_by_id_.constEnd()) {
            continue;
        }

        const MapItem &parent = map_items_.at(*parent_row);
        MapEdge edge;
        edge.source_id = parent.node.id;
        edge.target_id = item.node.id;
        edge.source_x = parent.x + kNodeWidth;
        edge.source_y = parent.y + kNodeHeight / 2;
        edge.target_x = item.x;
        edge.target_y = item.y + kNodeHeight / 2;
        map_edges_.push_back(edge);
    }

    for (const MapItem &item : map_items_) {
        const auto target_row = row_by_id_.constFind(item.node.link_target_id);
        if (!item.node.isLinked() || item.node.hasBrokenLink() || target_row == row_by_id_.constEnd()) {
            continue;
        }

        const MapItem &target = map_items_.at(*target_row);
        MapEdge edge;
        edge.source_id = item.node.id;
        edge.target_id = target.node.id;
        edge.source_x = item.x + kNodeWidth;
        edge.source_y = item.y + kNodeHeight / 2;
        edge.target_x = target.x;
        edge.target_y = target.y + kNodeHeight / 2;
        edge.link_edge = true;
        map_edges_.push_back(edge);
    }
}

void PromptGraphModel::updateContentBounds()
{
    int max_right = kLeftMargin + kNodeWidth;
    int max_bottom = kTopMargin + kNodeHeight;

    for (const MapItem &item : map_items_) {
        max_right = std::max(max_right, item.x + kNodeWidth);
        max_bottom = std::max(max_bottom, item.y + kNodeHeight);
    }

    content_width_ = std::max(640, max_right + kRightMargin);
    content_height_ = std::max(480, max_bottom + kBottomMargin);
}

QPoint PromptGraphModel::defaultPositionForNode(const QString &id) const
{
    const auto row = row_by_id_.constFind(id);
    if (row != row_by_id_.constEnd()) {
        const MapItem &item = map_items_.at(*row);
        return QPoint(kLeftMargin + item.depth * kHorizontalSpacing, kTopMargin);
    }
    return QPoint(kLeftMargin, kTopMargin);
}

int PromptGraphModel::rowForId(const QString &id) const
{
    if (id.isEmpty()) {
        return -1;
    }

    const auto row = row_by_id_.constFind(id);
    if (row != row_by_id_.constEnd()) {
        return *row;
    }
    return -1;
}

bool PromptGraphModel::matchesSearch(const PromptNode &node) const
{
    if (!hasActiveSearch()) {
        return false;
    }

    return exact_search_match_ids_.contains(node.id);
}

void PromptGraphModel::rebuildSearchFilter()
{
    exact_search_match_ids_.clear();
    search_visible_ids_.clear();

    if (!hasActiveFilter()) {
        return;
    }

    QSet<QString> filter_match_ids;
    if (hasActiveSearch()) {
        if (external_search_match_ids_.has_value()) {
            for (const QString &id : *external_search_match_ids_) {
                if (nodes_by_id_.contains(id)) {
                    exact_search_match_ids_.insert(id);
                }
            }
        } else {
            const QStringList tokens = searchTokens(search_text_);
            if (!tokens.isEmpty()) {
                for (const PromptNode &node : nodes_) {
                    const auto haystack = searchable_text_by_id_.constFind(node.id);
                    if (haystack == searchable_text_by_id_.constEnd()) {
                        continue;
                    }

                    bool matched = true;
                    for (const QString &token : tokens) {
                        if (!haystack.value().contains(token)) {
                            matched = false;
                            break;
                        }
                    }
                    if (matched) {
                        exact_search_match_ids_.insert(node.id);
                    }
                }
            }
        }
        filter_match_ids = exact_search_match_ids_;
    }

    if (hasActiveTagFilter()) {
        QSet<QString> tag_match_ids;
        for (const PromptNode &node : nodes_) {
            if (matchesTagFilter(node)) {
                tag_match_ids.insert(node.id);
            }
        }

        if (hasActiveSearch()) {
            QSet<QString> combined;
            for (const QString &id : std::as_const(filter_match_ids)) {
                if (tag_match_ids.contains(id)) {
                    combined.insert(id);
                }
            }
            filter_match_ids = combined;
            exact_search_match_ids_ = combined;
        } else {
            filter_match_ids = tag_match_ids;
        }
    }

    if (filter_match_ids.isEmpty()) {
        return;
    }

    const int visibility_mode = hasActiveSearch() ? search_mode_ : SearchMatchesWithAncestors;
    switch (visibility_mode) {
    case SearchMatchesOnly:
        search_visible_ids_ = filter_match_ids;
        break;
    case SearchMatchesWithAncestors:
        search_visible_ids_ = filter_match_ids;
        for (const QString &match_id : std::as_const(filter_match_ids)) {
            QString ancestor_id = nodes_by_id_.value(match_id).parent_id;
            QSet<QString> visited;
            while (!ancestor_id.isEmpty() && nodes_by_id_.contains(ancestor_id) && !visited.contains(ancestor_id)) {
                visited.insert(ancestor_id);
                search_visible_ids_.insert(ancestor_id);
                ancestor_id = nodes_by_id_.value(ancestor_id).parent_id;
            }
        }
        break;
    case SearchMatchingSubtrees: {
        std::function<void(const QString &)> add_subtree = [&](const QString &id) {
            if (search_visible_ids_.contains(id)) {
                return;
            }
            search_visible_ids_.insert(id);
            const QVector<PromptNode> children = children_by_parent_.value(id);
            for (const PromptNode &child : children) {
                add_subtree(child.id);
            }
        };

        for (const QString &match_id : std::as_const(filter_match_ids)) {
            add_subtree(match_id);
        }
        break;
    }
    default:
        search_visible_ids_ = filter_match_ids;
        break;
    }
}

void PromptGraphModel::rebuildStaticGraphCache()
{
    children_by_parent_.clear();
    root_nodes_.clear();
    automatic_positions_.clear();
    searchable_text_by_id_.clear();

    for (const PromptNode &node : nodes_) {
        children_by_parent_[node.parent_id].push_back(node);
        searchable_text_by_id_.insert(node.id, searchableTextForNode(node));
    }

    auto sort_children = [](QVector<PromptNode> &children) {
        std::sort(children.begin(), children.end(), [](const PromptNode &left, const PromptNode &right) {
            if (left.sort_order != right.sort_order) {
                return left.sort_order < right.sort_order;
            }
            return QString::localeAwareCompare(left.title, right.title) < 0;
        });
    };

    for (auto iter = children_by_parent_.begin(); iter != children_by_parent_.end(); ++iter) {
        sort_children(iter.value());
    }

    root_nodes_ = children_by_parent_.value(QString());
    if (root_nodes_.isEmpty()) {
        root_nodes_ = nodes_;
        sort_children(root_nodes_);
    }

    rebuildAutomaticPositionsForCurrentLayout();
}

bool PromptGraphModel::matchesMapFilter(const PromptNode &node) const
{
    if (map_filter_query_.isEmpty()) {
        return true;
    }

    const QStringList tokens = map_filter_query_.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    const QString searchable = searchable_text_by_id_.value(node.id);
    const QString title = node.title.toCaseFolded();
    const QString path = promptPathForNode(node.id).toCaseFolded();
    const QString id = node.id.toCaseFolded();
    const bool is_locked = locked_ids_.contains(node.id);
    const bool is_hidden = hidden_ids_.contains(node.id);
    const bool is_linked = node.isLinked();

    for (QString token : tokens) {
        bool negate = false;
        if (token.startsWith(QLatin1Char('-'))) {
            negate = true;
            token.remove(0, 1);
        }
        const QString normalized = token.toCaseFolded();
        bool matched = false;
        if (normalized.startsWith(QStringLiteral("tag:"))) {
            const QString tag_query = normalized.mid(4);
            matched = node.effectiveTags().toCaseFolded().contains(tag_query);
        } else if (normalized.startsWith(QStringLiteral("title:"))) {
            matched = textMatchesMapFilter(title, normalized.mid(6));
        } else if (normalized.startsWith(QStringLiteral("path:"))) {
            matched = textMatchesMapFilter(path, normalized.mid(5));
        } else if (normalized.startsWith(QStringLiteral("id:"))) {
            matched = textMatchesMapFilter(id, normalized.mid(3));
        } else if (normalized == QStringLiteral("locked:true") || normalized == QStringLiteral("locked")) {
            matched = is_locked;
        } else if (normalized == QStringLiteral("locked:false")) {
            matched = !is_locked;
        } else if (normalized == QStringLiteral("hidden:true") || normalized == QStringLiteral("hidden")) {
            matched = is_hidden;
        } else if (normalized == QStringLiteral("hidden:false")) {
            matched = !is_hidden;
        } else if (normalized == QStringLiteral("linked:true") || normalized == QStringLiteral("linked")) {
            matched = is_linked;
        } else if (normalized == QStringLiteral("linked:false")) {
            matched = !is_linked;
        } else {
            matched = searchable.contains(normalized) || path.contains(normalized);
        }

        if (negate) {
            matched = !matched;
        }
        if (!matched) {
            return false;
        }
    }
    return true;
}

bool PromptGraphModel::textMatchesMapFilter(const QString &text, const QString &query) const
{
    if (query.isEmpty()) {
        return true;
    }
    return text.contains(query.toCaseFolded());
}

QString PromptGraphModel::promptPathForNode(const QString &id) const
{
    if (!nodes_by_id_.contains(id)) {
        return QString();
    }

    QStringList parts;
    QString cursor = id;
    QSet<QString> visited;
    while (!cursor.isEmpty() && nodes_by_id_.contains(cursor) && !visited.contains(cursor)) {
        visited.insert(cursor);
        const PromptNode node = nodes_by_id_.value(cursor);
        parts.push_front(node.title);
        cursor = node.parent_id;
    }
    return parts.join(QStringLiteral(" / "));
}

void PromptGraphModel::rebuildAutomaticPositionsForCurrentLayout()
{
    const int effective_mode = effectiveLayoutMode();
    switch (effective_mode) {
    case LayoutForceDirected:
        automatic_positions_ = forceDirectedLayoutPositions(nodes_, children_by_parent_);
        break;
    case LayoutGrid:
        automatic_positions_ = gridLayoutPositions(nodes_, children_by_parent_);
        break;
    case LayoutHierarchical:
    default:
        automatic_positions_ = layeredLayoutPositions(nodes_, children_by_parent_);
        break;
    }

    for (const PromptNode &node : nodes_) {
        if (!locked_ids_.contains(node.id)) {
            continue;
        }
        QPoint locked_position(node.map_x, node.map_y);
        if (locked_position.x() < 0 || locked_position.y() < 0) {
            const auto fallback = automatic_positions_.constFind(node.id);
            locked_position = fallback != automatic_positions_.constEnd()
                ? *fallback
                : QPoint(kLeftMargin, kTopMargin);
        }
        automatic_positions_.insert(node.id, locked_position);
    }
}

QSet<QString> PromptGraphModel::subtreeIds(const QString &id) const
{
    QSet<QString> ids;
    if (id.isEmpty() || !nodes_by_id_.contains(id)) {
        return ids;
    }

    QVector<QString> stack;
    stack.push_back(id);
    while (!stack.isEmpty()) {
        const QString current = stack.back();
        stack.pop_back();
        if (ids.contains(current)) {
            continue;
        }
        ids.insert(current);
        const QVector<PromptNode> children = children_by_parent_.value(current);
        for (const PromptNode &child : children) {
            stack.push_back(child.id);
        }
    }
    return ids;
}


bool PromptGraphModel::matchesTagFilter(const PromptNode &node) const
{
    if (!hasActiveTagFilter()) {
        return true;
    }

    for (const QString &tag : node.effectiveTags().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        if (normalizedTagKey(tag) == tag_filter_key_) {
            return true;
        }
    }
    return false;
}

void PromptGraphModel::updateCurrentSearchResultIndex()
{
    current_search_result_index_ = -1;
    if (search_result_ids_.isEmpty()) {
        return;
    }

    const int selected_index = search_result_ids_.indexOf(selected_prompt_id_);
    current_search_result_index_ = selected_index >= 0 ? selected_index : 0;
}

QString PromptGraphModel::selectAdjacentSearchResult(int direction)
{
    if (search_result_ids_.isEmpty()) {
        return QString();
    }

    const int selected_index = search_result_ids_.indexOf(selected_prompt_id_);
    int next_index = -1;
    if (selected_index >= 0) {
        next_index = (selected_index + direction + search_result_ids_.size()) % search_result_ids_.size();
    } else {
        next_index = direction >= 0 ? 0 : search_result_ids_.size() - 1;
    }

    selectPrompt(search_result_ids_.at(next_index));
    return selected_prompt_id_;
}
