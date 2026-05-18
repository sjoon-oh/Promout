#pragma once

#include "prompt/promptnode.h"
#include "prompt/promptrevision.h"
#include "storage/databasemanager.h"

#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

class PromptRepository final
{
public:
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
    [[nodiscard]] bool updateNodeMapPosition(const QString &id, int map_x, int map_y, QString *error_message = nullptr);
    [[nodiscard]] bool clearAllNodeMapPositions(QString *error_message = nullptr);
    [[nodiscard]] std::optional<PromptNode> copySubtree(const QString &source_id,
                                                        const QString &new_parent_id,
                                                        const QString &root_title_override = QString(),
                                                        QString *error_message = nullptr);

    // Soft-delete / Trash API. removeNode() remains as a compatibility alias for trashNode().
    [[nodiscard]] bool trashNode(const QString &id, QString *error_message = nullptr);
    [[nodiscard]] bool restoreNode(const QString &id, QString *error_message = nullptr);
    [[nodiscard]] bool permanentlyRemoveNode(const QString &id, QString *error_message = nullptr);
    [[nodiscard]] bool removeNode(const QString &id, QString *error_message = nullptr);
    [[nodiscard]] bool clearAllNodes(QString *error_message = nullptr);

    [[nodiscard]] QString databasePath() const;
    [[nodiscard]] bool exportDatabaseToFile(const QString &destination_path, QString *error_message = nullptr) const;
    [[nodiscard]] bool replaceDatabaseWithFile(const QString &source_path, QString *error_message = nullptr);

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
    [[nodiscard]] std::optional<PromptNode> copySubtreeRecursive(const QString &source_id,
                                                                 const QString &new_parent_id,
                                                                 const QString &root_title_override,
                                                                 QString *error_message);

    DatabaseManager database_manager_;
};
