#include "prompt/promptgraphmodel.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>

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
} // namespace

PromptGraphModel::PromptGraphModel(QObject *parent)
    : QAbstractListModel(parent)
{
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
    return hasActiveSearch() || hasActiveTagFilter();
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

    rebuildMapItems();
    updateCurrentSearchResultIndex();

    if (!map_items_.isEmpty()) {
        Q_EMIT dataChanged(index(0, 0),
                           index(map_items_.size() - 1, 0),
                           {IsCollapsedRole, OutlineVisibleRole});
    }
    Q_EMIT searchResultsChanged();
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
        node.map_x = -1;
        node.map_y = -1;
        nodes_by_id_.insert(node.id, node);
    }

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

        const bool include_node = !hasActiveFilter() || search_visible_ids_.contains(node.id);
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

    automatic_positions_ = autoLayoutPositions(nodes_, children_by_parent_);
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
