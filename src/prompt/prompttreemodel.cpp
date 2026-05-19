#include "prompt/prompttreemodel.h"

#include <algorithm>
#include <functional>

namespace
{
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

int PromptTreeModel::TreeItem::row() const
{
    if (parent == nullptr) {
        return 0;
    }

    for (int index = 0; index < parent->children.size(); ++index) {
        if (parent->children.at(index).get() == this) {
            return index;
        }
    }
    return 0;
}

PromptTreeModel::PromptTreeModel(QObject *parent)
    : QAbstractItemModel(parent)
    , root_item_(std::make_unique<TreeItem>())
{
}

PromptTreeModel::~PromptTreeModel() = default;

QModelIndex PromptTreeModel::index(int row, int column, const QModelIndex &parent) const
{
    if (!hasIndex(row, column, parent)) {
        return QModelIndex();
    }

    TreeItem *parent_item = itemFromIndex(parent);
    if (parent_item == nullptr || row < 0 || row >= static_cast<int>(parent_item->children.size())) {
        return QModelIndex();
    }

    return createIndex(row, column, parent_item->children.at(row).get());
}

QModelIndex PromptTreeModel::parent(const QModelIndex &child) const
{
    if (!child.isValid()) {
        return QModelIndex();
    }

    TreeItem *child_item = itemFromIndex(child);
    if (child_item == nullptr || child_item->parent == nullptr || child_item->parent == root_item_.get()) {
        return QModelIndex();
    }

    TreeItem *parent_item = child_item->parent;
    return createIndex(parent_item->row(), 0, parent_item);
}

int PromptTreeModel::rowCount(const QModelIndex &parent) const
{
    if (parent.column() > 0) {
        return 0;
    }

    const TreeItem *parent_item = itemFromIndex(parent);
    return parent_item == nullptr ? 0 : static_cast<int>(parent_item->children.size());
}

int PromptTreeModel::columnCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent)
    return 1;
}

QVariant PromptTreeModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid()) {
        return QVariant();
    }

    const TreeItem *item = itemFromIndex(index);
    if (item == nullptr || item == root_item_.get()) {
        return QVariant();
    }

    switch (role) {
    case Qt::DisplayRole:
    case Qt::EditRole:
    case TitleRole:
        return item->node.title;
    case NodeIdRole:
        return item->node.id;
    case BodyRole:
        return item->node.effectiveBody();
    case DescriptionRole:
        return item->node.effectiveDescription();
    case TagsRole:
        return item->node.effectiveTags();
    case TagsDisplayRole:
        return tagsDisplay(item->node.effectiveTags());
    case ChildCountRole:
        return static_cast<int>(item->children.size());
    case IsSelectedRole:
        return item->node.id == selected_prompt_id_;
    case MatchesSearchRole:
        return matchesSearch(item->node);
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> PromptTreeModel::roleNames() const
{
    return {
        {NodeIdRole, "nodeId"},
        {TitleRole, "title"},
        {BodyRole, "body"},
        {DescriptionRole, "description"},
        {TagsRole, "tags"},
        {TagsDisplayRole, "tagsDisplay"},
        {ChildCountRole, "childCount"},
        {IsSelectedRole, "isSelected"},
        {MatchesSearchRole, "matchesSearch"},
    };
}

void PromptTreeModel::setNodes(const QVector<PromptNode> &nodes)
{
    beginResetModel();

    root_item_ = std::make_unique<TreeItem>();
    items_by_id_.clear();

    QHash<QString, PromptNode> node_by_id;
    QHash<QString, QVector<PromptNode>> children_by_parent;
    for (const PromptNode &node : nodes) {
        node_by_id.insert(node.id, node);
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

    QSet<QString> visited;
    std::function<void(TreeItem *, const PromptNode &)> append_node = [&](TreeItem *parent_item, const PromptNode &node) {
        if (visited.contains(node.id)) {
            return;
        }
        visited.insert(node.id);

        auto item = std::make_unique<TreeItem>();
        item->node = node;
        item->parent = parent_item;
        TreeItem *raw_item = item.get();
        parent_item->children.push_back(std::move(item));
        items_by_id_.insert(node.id, raw_item);

        const QVector<PromptNode> children = children_by_parent.value(node.id);
        for (const PromptNode &child : children) {
            append_node(raw_item, child);
        }
    };

    QVector<PromptNode> roots;
    for (const PromptNode &node : nodes) {
        if (node.parent_id.isEmpty() || !node_by_id.contains(node.parent_id)) {
            roots.push_back(node);
        }
    }
    sort_children(roots);

    for (const PromptNode &root : roots) {
        append_node(root_item_.get(), root);
    }

    // Defensive fallback for malformed cyclic data. Keep every stored node visible.
    for (const PromptNode &node : nodes) {
        if (!visited.contains(node.id)) {
            append_node(root_item_.get(), node);
        }
    }

    if (!selected_prompt_id_.isEmpty() && !items_by_id_.contains(selected_prompt_id_)) {
        selected_prompt_id_.clear();
        Q_EMIT selectedPromptIdChanged();
    }

    endResetModel();
}

QString PromptTreeModel::selectedPromptId() const
{
    return selected_prompt_id_;
}

void PromptTreeModel::selectPrompt(const QString &id)
{
    if (selected_prompt_id_ == id) {
        return;
    }

    TreeItem *old_item = items_by_id_.value(selected_prompt_id_, nullptr);
    TreeItem *new_item = items_by_id_.value(id, nullptr);

    selected_prompt_id_ = new_item == nullptr ? QString() : id;

    const QVector<int> roles = {IsSelectedRole};
    const QModelIndex old_index = indexForItem(old_item);
    if (old_index.isValid()) {
        Q_EMIT dataChanged(old_index, old_index, roles);
    }
    const QModelIndex new_index = indexForItem(new_item);
    if (new_index.isValid()) {
        Q_EMIT dataChanged(new_index, new_index, roles);
    }

    Q_EMIT selectedPromptIdChanged();
}

QString PromptTreeModel::searchText() const
{
    return search_text_;
}

void PromptTreeModel::setSearchText(const QString &search_text)
{
    const QString normalized = search_text.trimmed();
    if (search_text_ == normalized) {
        return;
    }

    search_text_ = normalized;
    emitSubtreeDataChanged(root_item_.get(), {MatchesSearchRole});
    Q_EMIT searchTextChanged();
}

PromptTreeModel::TreeItem *PromptTreeModel::itemFromIndex(const QModelIndex &index) const
{
    if (index.isValid()) {
        return static_cast<TreeItem *>(index.internalPointer());
    }
    return root_item_.get();
}

QModelIndex PromptTreeModel::indexForItem(TreeItem *item) const
{
    if (item == nullptr || item == root_item_.get() || item->parent == nullptr) {
        return QModelIndex();
    }
    return createIndex(item->row(), 0, item);
}

bool PromptTreeModel::matchesSearch(const PromptNode &node) const
{
    if (search_text_.isEmpty()) {
        return false;
    }

    const QString needle = search_text_.toCaseFolded();
    return node.title.toCaseFolded().contains(needle) || node.effectiveBody().toCaseFolded().contains(needle)
        || node.effectiveDescription().toCaseFolded().contains(needle) || node.effectiveTags().toCaseFolded().contains(needle);
}

void PromptTreeModel::emitSubtreeDataChanged(TreeItem *item, const QVector<int> &roles)
{
    if (item == nullptr) {
        return;
    }

    if (!item->children.empty()) {
        const QModelIndex parent_index = item == root_item_.get() ? QModelIndex() : indexForItem(item);
        const QModelIndex first = index(0, 0, parent_index);
        const QModelIndex last = index(static_cast<int>(item->children.size()) - 1, 0, parent_index);
        if (first.isValid() && last.isValid()) {
            Q_EMIT dataChanged(first, last, roles);
        }
    }

    for (const auto &child : item->children) {
        emitSubtreeDataChanged(child.get(), roles);
    }
}
