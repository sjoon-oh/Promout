#pragma once

#include <QSqlDatabase>
#include <QString>

class PromptDatabaseMigrator final
{
public:
    static constexpr int kTargetSchemaVersion = 10;

    struct MigrationResult
    {
        int previous_version = 0;
        int current_version = 0;
        bool migrated = false;
        QString backup_path;
    };

    PromptDatabaseMigrator() = delete;

    [[nodiscard]] static bool migrate(QSqlDatabase database,
                                      const QString &database_path,
                                      MigrationResult *result = nullptr,
                                      QString *error_message = nullptr);

    [[nodiscard]] static int schemaVersion(const QSqlDatabase &database, QString *error_message = nullptr);
};
