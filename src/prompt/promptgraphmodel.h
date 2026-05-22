#pragma once

#include "prompt/promptnode.h"

#include <QAbstractListModel>
#include <QHash>
#include <QPoint>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <QVariantList>

#include <optional>

class PromptRepository;

class PromptGraphModel final : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int contentWidth READ contentWidth NOTIFY mapGeometryChanged)
    Q_PROPERTY(int contentHeight READ contentHeight NOTIFY mapGeometryChanged)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    Q_PROPERTY(int searchMode READ searchMode WRITE setSearchMode NOTIFY searchModeChanged)
    Q_PROPERTY(bool hasActiveSearch READ hasActiveSearch NOTIFY searchTextChanged)
    Q_PROPERTY(QString tagFilter READ tagFilter WRITE setTagFilter NOTIFY tagFilterChanged)
    Q_PROPERTY(bool hasActiveTagFilter READ hasActiveTagFilter NOTIFY tagFilterChanged)
    Q_PROPERTY(bool hasActiveFilter READ hasActiveFilter NOTIFY filterChanged)
    Q_PROPERTY(int visiblePromptCount READ visiblePromptCount NOTIFY visiblePromptCountChanged)
    Q_PROPERTY(int searchResultCount READ searchResultCount NOTIFY searchResultsChanged)
    Q_PROPERTY(int currentSearchResultIndex READ currentSearchResultIndex NOTIFY searchResultsChanged)
    Q_PROPERTY(QString currentSearchResultId READ currentSearchResultId NOTIFY searchResultsChanged)
    Q_PROPERTY(int layoutMode READ layoutMode WRITE setLayoutMode NOTIFY layoutModeChanged)
    Q_PROPERTY(int effectiveLayoutMode READ effectiveLayoutMode NOTIFY layoutModeChanged)
    Q_PROPERTY(bool performanceMode READ performanceMode WRITE setPerformanceMode NOTIFY performanceModeChanged)
    Q_PROPERTY(int layoutNodeCap READ layoutNodeCap WRITE setLayoutNodeCap NOTIFY layoutModeChanged)
    Q_PROPERTY(QString mapFilterQuery READ mapFilterQuery WRITE setMapFilterQuery NOTIFY mapFilterQueryChanged)
    Q_PROPERTY(QStringList workspaceNames READ workspaceNames NOTIFY workspaceNamesChanged)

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
        MatchesSearchRole,
        OutlineVisibleRole,
        IsLinkedRole,
        LinkTargetIdRole,
        LinkTargetTitleRole,
        LinkBrokenRole,
        IsLockedRole,
        IsHiddenRole
    };
    Q_ENUM(Role)

    enum SearchMode {
        SearchMatchesOnly = 0,
        SearchMatchesWithAncestors = 1,
        SearchMatchingSubtrees = 2
    };
    Q_ENUM(SearchMode)

    enum LayoutMode {
        LayoutRadial = 0
    };
    Q_ENUM(LayoutMode)

    enum LayoutPreset {
        PresetExplore = 0,
        PresetStructure = 1,
        PresetOverview = 2
    };
    Q_ENUM(LayoutPreset)

    explicit PromptGraphModel(QObject *parent = nullptr);
    void setRepository(PromptRepository *repository);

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
    void setSearchTextWithExternalMatches(const QString &search_text, const QStringList &match_ids);
    void clearExternalSearchMatches();
    [[nodiscard]] int searchMode() const;
    void setSearchMode(int search_mode);
    [[nodiscard]] bool hasActiveSearch() const;
    [[nodiscard]] QString tagFilter() const;
    void setTagFilter(const QString &tag_filter);
    [[nodiscard]] bool hasActiveTagFilter() const;
    [[nodiscard]] bool hasActiveFilter() const;
    [[nodiscard]] int visiblePromptCount() const;
    [[nodiscard]] int searchResultCount() const;
    [[nodiscard]] int currentSearchResultIndex() const;
    [[nodiscard]] QString currentSearchResultId() const;
    [[nodiscard]] int layoutMode() const;
    void setLayoutMode(int layout_mode);
    [[nodiscard]] int effectiveLayoutMode() const;
    [[nodiscard]] bool performanceMode() const;
    void setPerformanceMode(bool enabled);
    [[nodiscard]] int layoutNodeCap() const;
    void setLayoutNodeCap(int node_cap);
    [[nodiscard]] QString mapFilterQuery() const;
    void setMapFilterQuery(const QString &query);
    [[nodiscard]] QStringList workspaceNames() const;

    Q_INVOKABLE void toggleCollapsed(const QString &id);
    Q_INVOKABLE void toggleLockedNode(const QString &id);
    Q_INVOKABLE bool isNodeLocked(const QString &id) const;
    Q_INVOKABLE void hideNode(const QString &id);
    Q_INVOKABLE void hideNodes(const QStringList &ids);
    Q_INVOKABLE void unhideNode(const QString &id);
    Q_INVOKABLE void unhideAllNodes();
    Q_INVOKABLE QStringList hiddenNodeIds() const;
    Q_INVOKABLE QVariantList visibleNodeItems(const QString &query = QString()) const;
    Q_INVOKABLE QVariantList hiddenNodeItems(const QString &query = QString()) const;
    Q_INVOKABLE void moveNode(const QString &id, int x, int y);
    Q_INVOKABLE void autoAlign();
    Q_INVOKABLE void setLayoutPreset(int preset);
    Q_INVOKABLE bool saveWorkspace(const QString &name);
    Q_INVOKABLE bool loadWorkspace(const QString &name);
    Q_INVOKABLE bool deleteWorkspace(const QString &name);
    Q_INVOKABLE int edgeCount() const;
    Q_INVOKABLE QVariantMap edgeAt(int index) const;
    Q_INVOKABLE QString selectNextSearchResult();
    Q_INVOKABLE QString selectPreviousSearchResult();

Q_SIGNALS:
    void selectedPromptIdChanged();
    void searchTextChanged();
    void searchModeChanged();
    void searchResultsChanged();
    void tagFilterChanged();
    void filterChanged();
    void visiblePromptCountChanged();
    void mapGeometryChanged();
    void layoutModeChanged();
    void performanceModeChanged();
    void mapFilterQueryChanged();
    void workspaceNamesChanged();

private:
    struct MapItem
    {
        PromptNode node;
        int depth = 0;
        int x = 0;
        int y = 0;
        int child_count = 0;
        bool collapsed = false;
        bool outline_visible = true;
    };

    struct MapEdge
    {
        QString source_id;
        QString target_id;
        int source_x = 0;
        int source_y = 0;
        int target_x = 0;
        int target_y = 0;
        bool link_edge = false;
    };

    void rebuildMapItems();
    void rebuildStaticGraphCache();
    void rebuildAutomaticPositionsForCurrentLayout();
    [[nodiscard]] QSet<QString> subtreeIds(const QString &id) const;
    [[nodiscard]] QPoint defaultPositionForNode(const QString &id) const;
    void rebuildMapEdges();
    void updateContentBounds();
    [[nodiscard]] int rowForId(const QString &id) const;
    [[nodiscard]] bool matchesSearch(const PromptNode &node) const;
    [[nodiscard]] bool matchesMapFilter(const PromptNode &node) const;
    [[nodiscard]] bool textMatchesMapFilter(const QString &text, const QString &query) const;
    [[nodiscard]] QString promptPathForNode(const QString &id) const;
    void rebuildSearchFilter();
    void updateCurrentSearchResultIndex();
    [[nodiscard]] QString selectAdjacentSearchResult(int direction);
    [[nodiscard]] bool matchesTagFilter(const PromptNode &node) const;

    QVector<PromptNode> nodes_;
    QVector<MapItem> map_items_;
    QVector<MapEdge> map_edges_;
    QHash<QString, PromptNode> nodes_by_id_;
    QHash<QString, QVector<PromptNode>> children_by_parent_;
    QVector<PromptNode> root_nodes_;
    QHash<QString, QPoint> automatic_positions_;
    QHash<QString, QString> searchable_text_by_id_;
    QHash<QString, int> row_by_id_;
    QSet<QString> exact_search_match_ids_;
    QSet<QString> search_visible_ids_;
    std::optional<QSet<QString>> external_search_match_ids_;
    QVector<QString> search_result_ids_;
    QSet<QString> collapsed_ids_;
    QSet<QString> locked_ids_;
    QSet<QString> hidden_ids_;
    QString selected_prompt_id_;
    QString search_text_;
    QString tag_filter_;
    QString tag_filter_key_;
    int search_mode_ = SearchMatchesWithAncestors;
    int layout_mode_ = LayoutRadial;
    bool performance_mode_ = false;
    int layout_node_cap_ = 280;
    QString map_filter_query_;
    QStringList workspace_names_;
    PromptRepository *repository_ = nullptr;
    int current_search_result_index_ = -1;
    int content_width_ = 640;
    int content_height_ = 480;
};
