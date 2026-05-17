#pragma once

#include "prompt/promptnode.h"

#include <QAbstractItemModel>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

#include <memory>
#include <vector>

class PromptTreeModel final : public QAbstractItemModel
{
    Q_OBJECT
    Q_PROPERTY(QString selectedPromptId READ selectedPromptId NOTIFY selectedPromptIdChanged)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)

public:
    enum Role {
        NodeIdRole = Qt::UserRole + 1,
        TitleRole,
        BodyRole,
        DescriptionRole,
        TagsRole,
        TagsDisplayRole,
        ChildCountRole,
        IsSelectedRole,
        MatchesSearchRole
    };
    Q_ENUM(Role)

    explicit PromptTreeModel(QObject *parent = nullptr);
    ~PromptTreeModel() override;

    [[nodiscard]] QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    [[nodiscard]] QModelIndex parent(const QModelIndex &child) const override;
    [[nodiscard]] int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    [[nodiscard]] int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setNodes(const QVector<PromptNode> &nodes);
    [[nodiscard]] QString selectedPromptId() const;
    void selectPrompt(const QString &id);

    [[nodiscard]] QString searchText() const;
    void setSearchText(const QString &search_text);

Q_SIGNALS:
    void selectedPromptIdChanged();
    void searchTextChanged();

private:
    struct TreeItem
    {
        PromptNode node;
        TreeItem *parent = nullptr;
        std::vector<std::unique_ptr<TreeItem>> children;

        [[nodiscard]] int row() const;
    };

    [[nodiscard]] TreeItem *itemFromIndex(const QModelIndex &index) const;
    [[nodiscard]] QModelIndex indexForItem(TreeItem *item) const;
    [[nodiscard]] bool matchesSearch(const PromptNode &node) const;
    void emitSubtreeDataChanged(TreeItem *item, const QVector<int> &roles);
    void rebuildIndexMap();

    std::unique_ptr<TreeItem> root_item_;
    QHash<QString, TreeItem *> items_by_id_;
    QString selected_prompt_id_;
    QString search_text_;
};
