#include "prompt/promptgraphmodel.h"

#include <algorithm>
#include <functional>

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
        return item.node.body;
    case DescriptionRole:
        return item.node.description;
    case TagsRole:
        return item.node.tags;
    case TagsDisplayRole:
        return tagsDisplay(item.node.tags);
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

    rebuildMapItems();
    endResetModel();
    Q_EMIT mapGeometryChanged();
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
        }
    }

    if (selected_prompt_id_ == id) {
        return;
    }

    const int old_row = rowForId(selected_prompt_id_);
    selected_prompt_id_ = id;
    const int new_row = rowForId(selected_prompt_id_);

    if (old_row >= 0) {
        const QModelIndex old_index = index(old_row, 0);
        Q_EMIT dataChanged(old_index, old_index, {IsSelectedRole});
    }
    if (new_row >= 0) {
        const QModelIndex new_index = index(new_row, 0);
        Q_EMIT dataChanged(new_index, new_index, {IsSelectedRole});
    }
    Q_EMIT selectedPromptIdChanged();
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
    const QString normalized = search_text.trimmed();
    if (search_text_ == normalized) {
        return;
    }

    search_text_ = normalized;
    if (!map_items_.isEmpty()) {
        Q_EMIT dataChanged(index(0, 0), index(map_items_.size() - 1, 0), {MatchesSearchRole});
    }
    Q_EMIT searchTextChanged();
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

    beginResetModel();
    rebuildMapItems();
    endResetModel();
    Q_EMIT mapGeometryChanged();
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

    beginResetModel();
    rebuildMapItems();
    endResetModel();
    Q_EMIT mapGeometryChanged();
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
    };
}

void PromptGraphModel::rebuildMapItems()
{
    QHash<QString, QVector<PromptNode>> children_by_parent;
    for (const PromptNode &node : nodes_) {
        children_by_parent[node.parent_id].push_back(node);
    }

    auto sort_children = [](QVector<PromptNode> &children) {
        std::sort(children.begin(), children.end(), [](const PromptNode &left, const PromptNode &right) {
            if (left.sort_order != right.sort_order) {
                return left.sort_order < right.sort_order;
            }
            return QString::localeAwareCompare(left.title, right.title) < 0;
        });
    };

    for (auto iter = children_by_parent.begin(); iter != children_by_parent.end(); ++iter) {
        sort_children(iter.value());
    }

    map_items_.clear();
    map_edges_.clear();

    int row = 0;
    QSet<QString> visited;

    std::function<void(const PromptNode &, int)> append_node = [&](const PromptNode &node, int depth) {
        if (visited.contains(node.id)) {
            return;
        }
        visited.insert(node.id);

        const QVector<PromptNode> children = children_by_parent.value(node.id);
        MapItem item;
        item.node = node;
        item.depth = depth;
        const QPoint default_position(kLeftMargin + depth * kHorizontalSpacing, kTopMargin + row * kVerticalSpacing);
        item.x = node.map_x >= 0 ? node.map_x : default_position.x();
        item.y = node.map_y >= 0 ? node.map_y : default_position.y();
        item.child_count = children.size();
        item.collapsed = collapsed_ids_.contains(node.id);
        map_items_.push_back(item);
        row += 1;

        if (item.collapsed) {
            return;
        }

        for (const PromptNode &child : children) {
            append_node(child, depth + 1);
        }
    };

    const QVector<PromptNode> roots = children_by_parent.value(QString());
    for (const PromptNode &root : roots) {
        append_node(root, 0);
    }

    // Defensive fallback: if old data contains orphaned nodes, keep them visible as roots
    // instead of silently losing them from the map.
    for (const PromptNode &node : nodes_) {
        if (!visited.contains(node.id)) {
            append_node(node, 0);
        }
    }

    rebuildMapEdges();
    updateContentBounds();
}

void PromptGraphModel::rebuildMapEdges()
{
    map_edges_.clear();

    QHash<QString, MapItem> item_by_id;
    for (const MapItem &item : map_items_) {
        item_by_id.insert(item.node.id, item);
    }

    for (const MapItem &item : map_items_) {
        if (item.node.parent_id.isEmpty() || !item_by_id.contains(item.node.parent_id)) {
            continue;
        }

        const MapItem parent = item_by_id.value(item.node.parent_id);
        MapEdge edge;
        edge.source_id = parent.node.id;
        edge.target_id = item.node.id;
        edge.source_x = parent.x + kNodeWidth;
        edge.source_y = parent.y + kNodeHeight / 2;
        edge.target_x = item.x;
        edge.target_y = item.y + kNodeHeight / 2;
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
    for (const MapItem &item : map_items_) {
        if (item.node.id == id) {
            return QPoint(kLeftMargin + item.depth * kHorizontalSpacing, kTopMargin);
        }
    }
    return QPoint(kLeftMargin, kTopMargin);
}

int PromptGraphModel::rowForId(const QString &id) const
{
    if (id.isEmpty()) {
        return -1;
    }

    for (int row = 0; row < map_items_.size(); ++row) {
        if (map_items_.at(row).node.id == id) {
            return row;
        }
    }
    return -1;
}

bool PromptGraphModel::matchesSearch(const PromptNode &node) const
{
    if (search_text_.isEmpty()) {
        return false;
    }

    const QString needle = search_text_.toCaseFolded();
    return node.title.toCaseFolded().contains(needle) || node.body.toCaseFolded().contains(needle)
        || node.description.toCaseFolded().contains(needle) || node.tags.toCaseFolded().contains(needle);
}
