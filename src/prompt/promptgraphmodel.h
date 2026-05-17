#pragma once

#include "prompt/promptnode.h"

#include <QAbstractListModel>
#include <QHash>
#include <QPoint>
#include <QSet>
#include <QString>
#include <QVariantMap>
#include <QVector>

#include <optional>

class PromptGraphModel final : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int contentWidth READ contentWidth NOTIFY mapGeometryChanged)
    Q_PROPERTY(int contentHeight READ contentHeight NOTIFY mapGeometryChanged)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)

public:
    enum Role {
        NodeIdRole = Qt::UserRole + 1,
        ParentIdRole,
        TitleRole,
        BodyRole,
        DescriptionRole,
        TagsRole,
        TagsDisplayRole,
        DepthRole,
        NodeXRole,
        NodeYRole,
        IsSelectedRole,
        ChildCountRole,
        IsCollapsedRole,
        MatchesSearchRole
    };
    Q_ENUM(Role)

    explicit PromptGraphModel(QObject *parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setNodes(const QVector<PromptNode> &nodes);
    [[nodiscard]] QVector<PromptNode> nodes() const;
    [[nodiscard]] std::optional<PromptNode> nodeById(const QString &id) const;
    [[nodiscard]] std::optional<PromptNode> firstVisibleNode() const;

    [[nodiscard]] QString selectedPromptId() const;
    void selectPrompt(const QString &id);

    [[nodiscard]] int contentWidth() const;
    [[nodiscard]] int contentHeight() const;

    [[nodiscard]] QString searchText() const;
    void setSearchText(const QString &search_text);

    Q_INVOKABLE void toggleCollapsed(const QString &id);
    Q_INVOKABLE void moveNode(const QString &id, int x, int y);
    Q_INVOKABLE void autoAlign();
    Q_INVOKABLE int edgeCount() const;
    Q_INVOKABLE QVariantMap edgeAt(int index) const;

Q_SIGNALS:
    void selectedPromptIdChanged();
    void searchTextChanged();
    void mapGeometryChanged();

private:
    struct MapItem
    {
        PromptNode node;
        int depth = 0;
        int x = 0;
        int y = 0;
        int child_count = 0;
        bool collapsed = false;
    };

    struct MapEdge
    {
        QString source_id;
        QString target_id;
        int source_x = 0;
        int source_y = 0;
        int target_x = 0;
        int target_y = 0;
    };

    void rebuildMapItems();
    [[nodiscard]] QPoint defaultPositionForNode(const QString &id) const;
    void rebuildMapEdges();
    void updateContentBounds();
    [[nodiscard]] int rowForId(const QString &id) const;
    [[nodiscard]] bool matchesSearch(const PromptNode &node) const;

    QVector<PromptNode> nodes_;
    QVector<MapItem> map_items_;
    QVector<MapEdge> map_edges_;
    QHash<QString, PromptNode> nodes_by_id_;
    QSet<QString> collapsed_ids_;
    QString selected_prompt_id_;
    QString search_text_;
    int content_width_ = 640;
    int content_height_ = 480;
};
