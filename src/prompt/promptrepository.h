#pragma once

#include "prompt/promptnode.h"
#include "storage/databasemanager.h"

#include <QString>
#include <QVector>

#include <optional>

class PromptRepository final
{
public:
    PromptRepository() = default;

    [[nodiscard]] bool open(const QString &database_path = QString(), QString *error_message = nullptr);
    void close();
    [[nodiscard]] bool initializeSchema(QString *error_message = nullptr);
    [[nodiscard]] bool seedIfEmpty(QString *error_message = nullptr);

    [[nodiscard]] QVector<PromptNode> loadNodes(QString *error_message = nullptr) const;
    [[nodiscard]] int nodeCount(QString *error_message = nullptr) const;

    [[nodiscard]] std::optional<PromptNode> createNode(const QString &parent_id,
                                                        const QString &title,
                                                        const QString &body,
                                                        const QString &description,
                                                        const QString &tags,
                                                        QString *error_message = nullptr);
    [[nodiscard]] bool updateNode(const QString &id,
                                  const QString &title,
                                  const QString &body,
                                  const QString &description,
                                  const QString &tags,
                                  QString *error_message = nullptr);
    [[nodiscard]] bool updateNodeParent(const QString &id, const QString &parent_id, QString *error_message = nullptr);
    [[nodiscard]] bool updateNodeMapPosition(const QString &id, int map_x, int map_y, QString *error_message = nullptr);
    [[nodiscard]] bool clearAllNodeMapPositions(QString *error_message = nullptr);
    [[nodiscard]] bool removeNode(const QString &id, QString *error_message = nullptr);

    [[nodiscard]] QString databasePath() const;
    [[nodiscard]] bool exportDatabaseToFile(const QString &destination_path, QString *error_message = nullptr) const;
    [[nodiscard]] bool replaceDatabaseWithFile(const QString &source_path, QString *error_message = nullptr);

private:
    [[nodiscard]] QString defaultDatabasePath() const;
    [[nodiscard]] int nextSortOrder(const QString &parent_id, QString *error_message = nullptr) const;
    [[nodiscard]] bool executeSql(const QString &sql, QString *error_message = nullptr) const;
    [[nodiscard]] bool columnExists(const QString &table_name, const QString &column_name, QString *error_message = nullptr) const;
    [[nodiscard]] bool ensureColumn(const QString &table_name, const QString &column_name, const QString &alter_sql, QString *error_message = nullptr) const;

    DatabaseManager database_manager_;
};
