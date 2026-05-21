#include <QtTest/QTest>

#include <QSet>

#include <algorithm>
#include <limits>

#include "prompt/promptgraphmodel.h"

namespace
{
PromptNode makeNode(const QString &id,
                    const QString &parent_id,
                    const QString &title,
                    const QString &body,
                    const QString &description,
                    const QString &tags,
                    int sort_order)
{
    PromptNode node;
    node.id = id;
    node.parent_id = parent_id;
    node.title = title;
    node.body = body;
    node.description = description;
    node.tags = tags;
    node.sort_order = sort_order;
    node.map_x = -1;
    node.map_y = -1;
    node.created_at = QStringLiteral("2026-01-01T00:00:00.000Z");
    node.updated_at = QStringLiteral("2026-01-01T00:00:00.000Z");
    return node;
}

QVector<PromptNode> sampleNodes()
{
    return {
        makeNode(QStringLiteral("root"), QString(), QStringLiteral("Root"), QStringLiteral("Root body"), QString(), QStringLiteral("core"), 0),
        makeNode(QStringLiteral("alpha"),
                 QStringLiteral("root"),
                 QStringLiteral("Alpha Coding"),
                 QStringLiteral("Write C++ and Qt prompts"),
                 QStringLiteral("Shared reusable prompt context"),
                 QStringLiteral("coding,qt"),
                 0),
        makeNode(QStringLiteral("debug"),
                 QStringLiteral("alpha"),
                 QStringLiteral("Debug Branch"),
                 QStringLiteral("Investigate a segfault trace"),
                 QStringLiteral("Failure analysis"),
                 QStringLiteral("debug"),
                 0),
        makeNode(QStringLiteral("research"),
                 QStringLiteral("root"),
                 QStringLiteral("Research Notes"),
                 QStringLiteral("Summarize paper evidence"),
                 QStringLiteral("Shared citation workflow"),
                 QStringLiteral("research,shared"),
                 1),
    };
}

QString nodeIdAt(const PromptGraphModel &model, int row)
{
    return model.data(model.index(row, 0), PromptGraphModel::NodeIdRole).toString();
}

bool matchesAt(const PromptGraphModel &model, int row)
{
    return model.data(model.index(row, 0), PromptGraphModel::MatchesSearchRole).toBool();
}

int rowOf(const PromptGraphModel &model, const QString &node_id)
{
    for (int row = 0; row < model.rowCount(); ++row) {
        if (nodeIdAt(model, row) == node_id) {
            return row;
        }
    }
    return -1;
}

int nodeXAt(const PromptGraphModel &model, const QString &node_id)
{
    const int row = rowOf(model, node_id);
    return row < 0 ? -1 : model.data(model.index(row, 0), PromptGraphModel::NodeXRole).toInt();
}

int nodeYAt(const PromptGraphModel &model, const QString &node_id)
{
    const int row = rowOf(model, node_id);
    return row < 0 ? -1 : model.data(model.index(row, 0), PromptGraphModel::NodeYRole).toInt();
}

bool outlineVisibleAt(const PromptGraphModel &model, const QString &node_id)
{
    const int row = rowOf(model, node_id);
    return row >= 0 && model.data(model.index(row, 0), PromptGraphModel::OutlineVisibleRole).toBool();
}

bool lockedAt(const PromptGraphModel &model, const QString &node_id)
{
    const int row = rowOf(model, node_id);
    return row >= 0 && model.data(model.index(row, 0), PromptGraphModel::IsLockedRole).toBool();
}
} // namespace

class PromptGraphModelTest final : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void filtersMatchesAcrossTitleBodyDescriptionAndTags();
    void filtersWithAncestorsAndMatchingSubtrees();
    void navigatesSearchResultsAndPreservesSelection();
    void tagFilterShowsMatchesWithAncestors();
    void tagFilterCombinesWithSearch();
    void externalSearchMatchesDriveFiltering();
    void clearSelectionLeavesNoSelectedNode();
    void collapseKeepsOverviewLayoutStable();
    void adaptiveLayoutWrapsLongSiblingLists();
    void adaptiveLayoutPrioritizesLargerRootSubtrees();
    void supportsLayoutModeSwitching();
    void keepsLockedNodesStableDuringAutoAlign();
    void fallsBackFromForceLayoutWhenNodeCapExceeded();
    void hidesAndRestoresNodes();
    void mapFilterQuerySupportsStructuredOperators();
    void workspaceSaveAndLoadRoundtrip();
};

void PromptGraphModelTest::filtersMatchesAcrossTitleBodyDescriptionAndTags()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());
    QCOMPARE(model.rowCount(), 4);

    model.setSearchMode(PromptGraphModel::SearchMatchesOnly);

    model.setSearchText(QStringLiteral("segfault"));
    QCOMPARE(model.searchResultCount(), 1);
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(nodeIdAt(model, 0), QStringLiteral("debug"));
    QVERIFY(matchesAt(model, 0));

    model.setSearchText(QStringLiteral("citation"));
    QCOMPARE(model.searchResultCount(), 1);
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(nodeIdAt(model, 0), QStringLiteral("research"));

    model.setSearchText(QStringLiteral("#qt"));
    QCOMPARE(model.searchResultCount(), 1);
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(nodeIdAt(model, 0), QStringLiteral("alpha"));

    model.setSearchText(QStringLiteral("Alpha"));
    QCOMPARE(model.searchResultCount(), 1);
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(nodeIdAt(model, 0), QStringLiteral("alpha"));
}

void PromptGraphModelTest::filtersWithAncestorsAndMatchingSubtrees()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());

    model.setSearchMode(PromptGraphModel::SearchMatchesWithAncestors);
    model.setSearchText(QStringLiteral("segfault"));
    QCOMPARE(model.searchResultCount(), 1);
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(nodeIdAt(model, 0), QStringLiteral("root"));
    QCOMPARE(nodeIdAt(model, 1), QStringLiteral("alpha"));
    QCOMPARE(nodeIdAt(model, 2), QStringLiteral("debug"));
    QVERIFY(!matchesAt(model, 0));
    QVERIFY(!matchesAt(model, 1));
    QVERIFY(matchesAt(model, 2));

    model.setSearchMode(PromptGraphModel::SearchMatchingSubtrees);
    model.setSearchText(QStringLiteral("Alpha"));
    QCOMPARE(model.searchResultCount(), 1);
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(nodeIdAt(model, 0), QStringLiteral("alpha"));
    QCOMPARE(nodeIdAt(model, 1), QStringLiteral("debug"));
    QCOMPARE(model.edgeCount(), 1);
}

void PromptGraphModelTest::navigatesSearchResultsAndPreservesSelection()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());
    model.selectPrompt(QStringLiteral("root"));
    QCOMPARE(model.selectedPromptId(), QStringLiteral("root"));

    model.setSearchMode(PromptGraphModel::SearchMatchesWithAncestors);
    model.setSearchText(QStringLiteral("shared"));
    QCOMPARE(model.selectedPromptId(), QStringLiteral("root"));
    QCOMPARE(model.searchResultCount(), 2);
    QCOMPARE(model.currentSearchResultIndex(), 0);

    QCOMPARE(model.selectNextSearchResult(), QStringLiteral("alpha"));
    QCOMPARE(model.selectedPromptId(), QStringLiteral("alpha"));
    QCOMPARE(model.currentSearchResultIndex(), 0);

    QCOMPARE(model.selectNextSearchResult(), QStringLiteral("research"));
    QCOMPARE(model.selectedPromptId(), QStringLiteral("research"));
    QCOMPARE(model.currentSearchResultIndex(), 1);

    QCOMPARE(model.selectPreviousSearchResult(), QStringLiteral("alpha"));
    QCOMPARE(model.selectedPromptId(), QStringLiteral("alpha"));
    QCOMPARE(model.currentSearchResultIndex(), 0);

    model.setSearchText(QStringLiteral("does-not-exist"));
    QCOMPARE(model.searchResultCount(), 0);
    QCOMPARE(model.rowCount(), 0);
    QCOMPARE(model.selectedPromptId(), QStringLiteral("alpha"));

    model.setSearchText(QString());
    QCOMPARE(model.rowCount(), 4);
    QCOMPARE(model.selectedPromptId(), QStringLiteral("alpha"));
}



void PromptGraphModelTest::tagFilterShowsMatchesWithAncestors()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());

    model.setTagFilter(QStringLiteral("#debug"));
    QVERIFY(model.hasActiveTagFilter());
    QVERIFY(model.hasActiveFilter());
    QCOMPARE(model.visiblePromptCount(), 3);
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(nodeIdAt(model, 0), QStringLiteral("root"));
    QCOMPARE(nodeIdAt(model, 1), QStringLiteral("alpha"));
    QCOMPARE(nodeIdAt(model, 2), QStringLiteral("debug"));

    model.setTagFilter(QStringLiteral("does-not-exist"));
    QVERIFY(model.hasActiveTagFilter());
    QCOMPARE(model.visiblePromptCount(), 0);
    QCOMPARE(model.rowCount(), 0);

    model.setTagFilter(QString());
    QVERIFY(!model.hasActiveTagFilter());
    QVERIFY(!model.hasActiveFilter());
    QCOMPARE(model.visiblePromptCount(), 4);
}

void PromptGraphModelTest::tagFilterCombinesWithSearch()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());
    model.setSearchMode(PromptGraphModel::SearchMatchesWithAncestors);
    model.setTagFilter(QStringLiteral("shared"));

    model.setSearchText(QStringLiteral("citation"));
    QCOMPARE(model.searchResultCount(), 1);
    QCOMPARE(model.visiblePromptCount(), 2);
    QCOMPARE(nodeIdAt(model, 0), QStringLiteral("root"));
    QCOMPARE(nodeIdAt(model, 1), QStringLiteral("research"));
    QVERIFY(matchesAt(model, 1));

    model.setSearchText(QStringLiteral("segfault"));
    QCOMPARE(model.searchResultCount(), 0);
    QCOMPARE(model.visiblePromptCount(), 0);
}

void PromptGraphModelTest::externalSearchMatchesDriveFiltering()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());
    model.setSearchMode(PromptGraphModel::SearchMatchesWithAncestors);

    model.setSearchTextWithExternalMatches(QStringLiteral("fts-only"), QStringList{QStringLiteral("research")});
    QCOMPARE(model.searchText(), QStringLiteral("fts-only"));
    QCOMPARE(model.searchResultCount(), 1);
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(nodeIdAt(model, 0), QStringLiteral("root"));
    QCOMPARE(nodeIdAt(model, 1), QStringLiteral("research"));
    QVERIFY(!matchesAt(model, 0));
    QVERIFY(matchesAt(model, 1));

    model.setSearchTextWithExternalMatches(QStringLiteral("fts-only"), QStringList{QStringLiteral("does-not-exist")});
    QCOMPARE(model.searchResultCount(), 0);
    QCOMPARE(model.rowCount(), 0);

    model.setSearchText(QStringLiteral("segfault"));
    QCOMPARE(model.searchResultCount(), 1);
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(nodeIdAt(model, 2), QStringLiteral("debug"));
}


void PromptGraphModelTest::clearSelectionLeavesNoSelectedNode()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());

    model.selectPrompt(QStringLiteral("alpha"));
    QCOMPARE(model.selectedPromptId(), QStringLiteral("alpha"));

    model.selectPrompt(QString());
    QVERIFY(model.selectedPromptId().isEmpty());
    for (int row = 0; row < model.rowCount(); ++row) {
        QVERIFY(!model.data(model.index(row, 0), PromptGraphModel::IsSelectedRole).toBool());
    }
}


void PromptGraphModelTest::collapseKeepsOverviewLayoutStable()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());

    const int debug_x = nodeXAt(model, QStringLiteral("debug"));
    const int debug_y = nodeYAt(model, QStringLiteral("debug"));
    const int research_x = nodeXAt(model, QStringLiteral("research"));
    const int research_y = nodeYAt(model, QStringLiteral("research"));

    QVERIFY(outlineVisibleAt(model, QStringLiteral("debug")));
    model.toggleCollapsed(QStringLiteral("alpha"));

    QCOMPARE(model.rowCount(), 4);
    QCOMPARE(nodeXAt(model, QStringLiteral("debug")), debug_x);
    QCOMPARE(nodeYAt(model, QStringLiteral("debug")), debug_y);
    QCOMPARE(nodeXAt(model, QStringLiteral("research")), research_x);
    QCOMPARE(nodeYAt(model, QStringLiteral("research")), research_y);
    QVERIFY(!outlineVisibleAt(model, QStringLiteral("debug")));
}

void PromptGraphModelTest::adaptiveLayoutWrapsLongSiblingLists()
{
    QVector<PromptNode> nodes;
    nodes.push_back(makeNode(QStringLiteral("root"), QString(), QStringLiteral("Root"), QString(), QString(), QString(), 0));
    for (int index = 0; index < 12; ++index) {
        nodes.push_back(makeNode(QStringLiteral("child-%1").arg(index),
                                 QStringLiteral("root"),
                                 QStringLiteral("Child %1").arg(index),
                                 QString(),
                                 QString(),
                                 QString(),
                                 index));
    }

    PromptGraphModel model;
    model.setNodes(nodes);

    QSet<int> child_x_positions;
    int min_child_y = std::numeric_limits<int>::max();
    int max_child_y = std::numeric_limits<int>::min();
    for (int index = 0; index < 12; ++index) {
        const QString id = QStringLiteral("child-%1").arg(index);
        child_x_positions.insert(nodeXAt(model, id));
        min_child_y = std::min(min_child_y, nodeYAt(model, id));
        max_child_y = std::max(max_child_y, nodeYAt(model, id));
    }

    QVERIFY(child_x_positions.size() > 1);
    QVERIFY(max_child_y - min_child_y < 600);
}

void PromptGraphModelTest::adaptiveLayoutPrioritizesLargerRootSubtrees()
{
    QVector<PromptNode> nodes;
    nodes.push_back(makeNode(QStringLiteral("small-root"), QString(), QStringLiteral("Small Root"), QString(), QString(), QString(), 0));
    nodes.push_back(makeNode(QStringLiteral("small-child"), QStringLiteral("small-root"), QStringLiteral("Small Child"), QString(), QString(), QString(), 0));

    nodes.push_back(makeNode(QStringLiteral("large-root"), QString(), QStringLiteral("Large Root"), QString(), QString(), QString(), 1));
    for (int index = 0; index < 10; ++index) {
        nodes.push_back(makeNode(QStringLiteral("large-child-%1").arg(index),
                                 QStringLiteral("large-root"),
                                 QStringLiteral("Large Child %1").arg(index),
                                 QString(),
                                 QString(),
                                 QString(),
                                 index));
    }

    PromptGraphModel model;
    model.setNodes(nodes);

    const int large_root_x = nodeXAt(model, QStringLiteral("large-root"));
    const int small_root_x = nodeXAt(model, QStringLiteral("small-root"));

    QVERIFY(large_root_x <= small_root_x);
}

void PromptGraphModelTest::supportsLayoutModeSwitching()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());

    model.setLayoutMode(PromptGraphModel::LayoutGrid);
    const int grid_x = nodeXAt(model, QStringLiteral("alpha"));
    const int grid_y = nodeYAt(model, QStringLiteral("alpha"));

    model.setLayoutMode(PromptGraphModel::LayoutForceDirected);
    const int force_x = nodeXAt(model, QStringLiteral("alpha"));
    const int force_y = nodeYAt(model, QStringLiteral("alpha"));

    model.setLayoutMode(PromptGraphModel::LayoutHierarchical);
    const int hierarchical_x = nodeXAt(model, QStringLiteral("alpha"));
    const int hierarchical_y = nodeYAt(model, QStringLiteral("alpha"));

    QVERIFY(grid_x >= 0 && grid_y >= 0);
    QVERIFY(force_x >= 0 && force_y >= 0);
    QVERIFY(hierarchical_x >= 0 && hierarchical_y >= 0);
    QVERIFY(grid_x != force_x || grid_y != force_y);
}

void PromptGraphModelTest::keepsLockedNodesStableDuringAutoAlign()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());

    model.moveNode(QStringLiteral("alpha"), 920, 510);
    model.toggleLockedNode(QStringLiteral("alpha"));
    QVERIFY(lockedAt(model, QStringLiteral("alpha")));

    const int locked_x = nodeXAt(model, QStringLiteral("alpha"));
    const int locked_y = nodeYAt(model, QStringLiteral("alpha"));

    model.autoAlign();

    QCOMPARE(nodeXAt(model, QStringLiteral("alpha")), locked_x);
    QCOMPARE(nodeYAt(model, QStringLiteral("alpha")), locked_y);
}

void PromptGraphModelTest::fallsBackFromForceLayoutWhenNodeCapExceeded()
{
    QVector<PromptNode> nodes;
    nodes.push_back(makeNode(QStringLiteral("root"), QString(), QStringLiteral("Root"), QString(), QString(), QString(), 0));
    for (int index = 0; index < 16; ++index) {
        nodes.push_back(makeNode(QStringLiteral("n-%1").arg(index),
                                 QStringLiteral("root"),
                                 QStringLiteral("Node %1").arg(index),
                                 QString(),
                                 QString(),
                                 QString(),
                                 index));
    }

    PromptGraphModel model;
    model.setNodes(nodes);
    model.setLayoutNodeCap(8);
    model.setPerformanceMode(false);
    model.setLayoutMode(PromptGraphModel::LayoutForceDirected);

    QCOMPARE(model.effectiveLayoutMode(), static_cast<int>(PromptGraphModel::LayoutHierarchical));
}

void PromptGraphModelTest::hidesAndRestoresNodes()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());
    QCOMPARE(model.rowCount(), 4);

    model.hideNode(QStringLiteral("alpha"));
    QCOMPARE(model.rowCount(), 3);
    QVERIFY(!model.hiddenNodeIds().isEmpty());

    model.unhideNode(QStringLiteral("alpha"));
    QCOMPARE(model.rowCount(), 4);
}

void PromptGraphModelTest::mapFilterQuerySupportsStructuredOperators()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());

    model.setMapFilterQuery(QStringLiteral("tag:qt"));
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(nodeIdAt(model, 0), QStringLiteral("alpha"));

    model.setMapFilterQuery(QStringLiteral("title:Research"));
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(nodeIdAt(model, 0), QStringLiteral("research"));

    model.setMapFilterQuery(QStringLiteral("path:Root"));
    QVERIFY(model.rowCount() >= 1);

    model.setMapFilterQuery(QString());
    QCOMPARE(model.rowCount(), 4);
}

void PromptGraphModelTest::workspaceSaveAndLoadRoundtrip()
{
    PromptGraphModel model;
    model.setNodes(sampleNodes());

    model.setLayoutMode(PromptGraphModel::LayoutGrid);
    model.setMapFilterQuery(QStringLiteral("tag:qt"));
    model.hideNode(QStringLiteral("debug"));
    model.toggleLockedNode(QStringLiteral("alpha"));

    const QString name = QStringLiteral("test-workspace-roundtrip");
    QVERIFY(model.saveWorkspace(name));

    model.setLayoutMode(PromptGraphModel::LayoutHierarchical);
    model.setMapFilterQuery(QString());
    model.unhideAllNodes();
    model.toggleLockedNode(QStringLiteral("alpha"));

    QVERIFY(model.loadWorkspace(name));
    QCOMPARE(model.layoutMode(), static_cast<int>(PromptGraphModel::LayoutGrid));
    QCOMPARE(model.mapFilterQuery(), QStringLiteral("tag:qt"));
    QVERIFY(model.hiddenNodeIds().contains(QStringLiteral("debug")));
    QVERIFY(lockedAt(model, QStringLiteral("alpha")));
    QVERIFY(model.deleteWorkspace(name));
}

QTEST_MAIN(PromptGraphModelTest)
#include "test_promptgraphmodel.moc"
