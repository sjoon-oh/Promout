#pragma once

#include "prompt/promptnode.h"
#include "prompt/promptrevision.h"
#include "storage/databasemanager.h"

#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <optional>

class PromptRepository final
{
public:
    struct PromptLink
    {
        QString alias_prompt_id;
        QString target_prompt_id;
        QString created_at;
        QString updated_at;
    };

    enum class SearchBackend {
        Auto,
        Fts5,
        Fallback
    };

    PromptRepository() = default;

    [[nodiscard]] bool open(const QString &database_path = QString(), QString *error_message = nullptr);
    void close();
    [[nodiscard]] bool initializeSchema(QString *error_message = nullptr);
    [[nodiscard]] int schemaVersion(QString *error_message = nullptr) const;
    [[nodiscard]] static int targetSchemaVersion();
    [[nodiscard]] bool seedIfEmpty(QString *error_message = nullptr);

    [[nodiscard]] bool beginTransaction(QString *error_message = nullptr);
    [[nodiscard]] bool commitTransaction(QString *error_message = nullptr);
    void rollbackTransaction();

    [[nodiscard]] QVector<PromptNode> loadNodes(QString *error_message = nullptr) const;
    [[nodiscard]] QVector<PromptNode> loadTrashedNodes(QString *error_message = nullptr) const;
    [[nodiscard]] QVector<PromptRevision> loadRevisions(const QString &prompt_id, QString *error_message = nullptr) const;
    [[nodiscard]] std::optional<PromptRevision> loadRevision(const QString &revision_id, QString *error_message = nullptr) const;
    [[nodiscard]] int nodeCount(QString *error_message = nullptr) const;
    [[nodiscard]] int trashCount(QString *error_message = nullptr) const;
    [[nodiscard]] int subtreeCount(const QString &id, QString *error_message = nullptr) const;
    [[nodiscard]] bool isFullTextSearchAvailable(QString *error_message = nullptr) const;
    [[nodiscard]] QStringList searchPromptIds(const QString &search_text, QString *error_message = nullptr) const;
    [[nodiscard]] QStringList searchPromptIds(const QString &search_text, SearchBackend backend, QString *error_message = nullptr) const;
    [[nodiscard]] bool rebuildFullTextSearchIndex(QString *error_message = nullptr);

    [[nodiscard]] QStringList loadTagNames(QString *error_message = nullptr) const;
    [[nodiscard]] QStringList promptIdsForTag(const QString &tag_name, QString *error_message = nullptr) const;
    [[nodiscard]] bool renameTag(const QString &old_name, const QString &new_name, QString *error_message = nullptr);
    [[nodiscard]] bool mergeTags(const QString &source_name, const QString &target_name, QString *error_message = nullptr);
    [[nodiscard]] bool deleteTag(const QString &tag_name, QString *error_message = nullptr);

    [[nodiscard]] std::optional<PromptNode> createNode(const QString &parent_id,
                                                        const QString &title,
                                                        const QString &body,
                                                        const QString &description,
                                                        const QString &tags,
                                                        QString *error_message = nullptr);
    [[nodiscard]] std::optional<PromptNode> createNodeWithMetadata(const QString &id,
                                                                    const QString &parent_id,
                                                                    const QString &title,
                                                                    const QString &body,
                                                                    const QString &description,
                                                                    const QString &tags,
                                                                    int sort_order,
                                                                    int map_x,
                                                                    int map_y,
                                                                    const QString &created_at,
                                                                    const QString &updated_at,
                                                                    QString *error_message = nullptr);
    [[nodiscard]] bool updateNode(const QString &id,
                                  const QString &title,
                                  const QString &body,
                                  const QString &description,
                                  const QString &tags,
                                  QString *error_message = nullptr);
    [[nodiscard]] bool restoreRevision(const QString &revision_id, QString *error_message = nullptr);
    [[nodiscard]] bool updateNodeParent(const QString &id, const QString &parent_id, QString *error_message = nullptr);
    [[nodiscard]] bool updateNodeLockState(const QString &id, bool locked, QString *error_message = nullptr);
    [[nodiscard]] bool updateNodeMapPosition(const QString &id, int map_x, int map_y, QString *error_message = nullptr);
    [[nodiscard]] bool clearAllNodeMapPositions(QString *error_message = nullptr);
    [[nodiscard]] std::optional<PromptNode> copySubtree(const QString &source_id,
                                                        const QString &new_parent_id,
                                                        const QString &root_title_override = QString(),
                                                        QString *error_message = nullptr);
    [[nodiscard]] std::optional<PromptNode> createLinkedNode(const QString &parent_id,
                                                            const QString &target_id,
                                                            const QString &alias_title = QString(),
                                                            QString *error_message = nullptr);
    [[nodiscard]] bool unlinkNode(const QString &alias_id, QString *error_message = nullptr);
    [[nodiscard]] std::optional<PromptLink> loadLinkForAlias(const QString &alias_id, QString *error_message = nullptr) const;
    [[nodiscard]] bool hasLinksToPrompt(const QString &target_id, QString *error_message = nullptr) const;

    // Soft-delete / Trash API. removeNode() remains as a compatibility alias for trashNode().
    [[nodiscard]] bool trashNode(const QString &id, QString *error_message = nullptr);
    [[nodiscard]] bool restoreNode(const QString &id, QString *error_message = nullptr);
    [[nodiscard]] bool permanentlyRemoveNode(const QString &id, QString *error_message = nullptr);
    [[nodiscard]] bool removeNode(const QString &id, QString *error_message = nullptr);
    [[nodiscard]] bool clearAllNodes(QString *error_message = nullptr);

    [[nodiscard]] QString databasePath() const;
    [[nodiscard]] bool exportDatabaseToFile(const QString &destination_path, QString *error_message = nullptr) const;
    [[nodiscard]] bool replaceDatabaseWithFile(const QString &source_path, QString *error_message = nullptr);
    [[nodiscard]] bool recordPromptUsageEvent(const QString &prompt_id,
                                              const QString &action,
                                              int text_chars,
                                              int estimated_tokens,
                                              QString *error_message = nullptr);
    [[nodiscard]] QVariantMap loadGlobalUsageStats(QString *error_message = nullptr) const;
    [[nodiscard]] QVariantMap loadLibraryContentStats(QString *error_message = nullptr) const;
    [[nodiscard]] QVariantList loadPopularPromptStats(int limit, QString *error_message = nullptr) const;
    [[nodiscard]] QVariantList loadUsageTimelineStats(const QString &bucket, int limit, QString *error_message = nullptr) const;

private:
    [[nodiscard]] QString defaultDatabasePath() const;
    [[nodiscard]] int nextSortOrder(const QString &parent_id, QString *error_message = nullptr) const;
    [[nodiscard]] std::optional<PromptNode> loadNodeById(const QString &id, QString *error_message = nullptr) const;
    [[nodiscard]] bool insertRevisionNoTransaction(const PromptNode &node, const QString &change_summary, QString *error_message = nullptr);
    [[nodiscard]] bool updateNodeNoRevision(const QString &id,
                                            const QString &title,
                                            const QString &body,
                                            const QString &description,
                                            const QString &tags,
                                            QString *error_message = nullptr);
    [[nodiscard]] QVector<PromptNode> loadChildrenOf(const QString &parent_id, QString *error_message = nullptr) const;
    [[nodiscard]] QStringList subtreeIds(const QString &id, QString *error_message = nullptr) const;
    [[nodiscard]] QString resolveLinkTargetId(const QString &id, QString *error_message = nullptr) const;
    [[nodiscard]] QString resolveLinkTargetIdNoTransaction(const QString &id, QString *error_message = nullptr) const;
    [[nodiscard]] std::optional<PromptNode> copySubtreeRecursive(const QString &source_id,
                                                                 const QString &new_parent_id,
                                                                 const QString &root_title_override,
                                                                 QString *error_message);
    [[nodiscard]] QStringList searchPromptIdsWithFts5(const QStringList &tokens,
                                                      bool include_trashed,
                                                      QString *error_message = nullptr) const;
    [[nodiscard]] QStringList searchPromptIdsWithFallback(const QStringList &tokens,
                                                          bool include_trashed,
                                                          QString *error_message = nullptr) const;
    [[nodiscard]] std::optional<QString> ensureTagNoTransaction(const QString &tag_name, QString *error_message = nullptr);
    [[nodiscard]] bool setPromptTagsNoTransaction(const QString &prompt_id,
                                                  const QString &tags,
                                                  const QString &timestamp,
                                                  bool touch_updated_at,
                                                  QString *error_message = nullptr);
    [[nodiscard]] bool refreshTagCacheForPromptsNoTransaction(const QStringList &prompt_ids,
                                                              const QString &timestamp,
                                                              bool touch_updated_at,
                                                              QString *error_message = nullptr);
    [[nodiscard]] QStringList promptIdsForTagIdNoTransaction(const QString &tag_id, bool include_trashed, QString *error_message = nullptr) const;

    DatabaseManager database_manager_;
    int transaction_depth_ = 0;
    mutable std::optional<bool> fts5_available_cache_;
};
