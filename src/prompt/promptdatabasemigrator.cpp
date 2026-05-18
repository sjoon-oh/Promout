#include "prompt/promptdatabasemigrator.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace
{
QString nowUtcIso()
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}

void setError(QString *error_message, const QString &message)
{
    if (error_message != nullptr) {
        *error_message = message;
    }
}

bool executeSql(const QSqlDatabase &database, const QString &sql, QString *error_message = nullptr)
{
    QSqlQuery query(database);
    if (!query.exec(sql)) {
        setError(error_message, query.lastError().text());
        return false;
    }
    return true;
}

bool tableExists(const QSqlDatabase &database, const QString &table_name, QString *error_message = nullptr)
{
    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT name FROM sqlite_master WHERE type = 'table' AND name = :name"));
    query.bindValue(QStringLiteral(":name"), table_name);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }
    return query.next();
}

bool columnExists(const QSqlDatabase &database,
                  const QString &table_name,
                  const QString &column_name,
                  QString *error_message = nullptr)
{
    QSqlQuery query(database);
    if (!query.exec(QStringLiteral("PRAGMA table_info(%1)").arg(table_name))) {
        setError(error_message, query.lastError().text());
        return false;
    }

    while (query.next()) {
        if (query.value(1).toString() == column_name) {
            return true;
        }
    }
    return false;
}

bool ensureColumn(const QSqlDatabase &database,
                  const QString &table_name,
                  const QString &column_name,
                  const QString &alter_sql,
                  QString *error_message = nullptr)
{
    QString local_error;
    if (columnExists(database, table_name, column_name, &local_error)) {
        return true;
    }
    if (!local_error.isEmpty()) {
        setError(error_message, local_error);
        return false;
    }
    return executeSql(database, alter_sql, error_message);
}

bool setMetadataValue(const QSqlDatabase &database, const QString &key, const QString &value, QString *error_message = nullptr)
{
    QSqlQuery query(database);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO app_metadata(key, value) VALUES(:key, :value)"));
    query.bindValue(QStringLiteral(":key"), key);
    query.bindValue(QStringLiteral(":value"), value);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }
    return true;
}

bool recordMigration(const QSqlDatabase &database, int version, const QString &name, QString *error_message = nullptr)
{
    QSqlQuery query(database);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO schema_migrations(version, name, applied_at) "
                                 "VALUES(:version, :name, :applied_at)"));
    query.bindValue(QStringLiteral(":version"), version);
    query.bindValue(QStringLiteral(":name"), name);
    query.bindValue(QStringLiteral(":applied_at"), nowUtcIso());
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }

    return setMetadataValue(database, QStringLiteral("schema_version"), QString::number(version), error_message);
}

int storedSchemaVersion(const QSqlDatabase &database, QString *error_message = nullptr)
{
    QString local_error;
    if (!tableExists(database, QStringLiteral("app_metadata"), &local_error)) {
        if (!local_error.isEmpty()) {
            setError(error_message, local_error);
            return -1;
        }
        return 0;
    }

    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT value FROM app_metadata WHERE key = 'schema_version'"));
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return -1;
    }
    if (!query.next()) {
        return 0;
    }

    bool ok = false;
    const int version = query.value(0).toString().toInt(&ok);
    if (!ok || version < 0) {
        setError(error_message, QStringLiteral("Invalid schema_version value in app_metadata."));
        return -1;
    }
    return version;
}

bool hasExistingPromoutSchema(const QSqlDatabase &database, QString *error_message = nullptr)
{
    QString local_error;
    const bool has_prompt_nodes = tableExists(database, QStringLiteral("prompt_nodes"), &local_error);
    if (!local_error.isEmpty()) {
        setError(error_message, local_error);
        return false;
    }
    if (has_prompt_nodes) {
        return true;
    }

    const bool has_metadata = tableExists(database, QStringLiteral("app_metadata"), &local_error);
    if (!local_error.isEmpty()) {
        setError(error_message, local_error);
        return false;
    }
    return has_metadata;
}

QString migrationBackupPath(const QString &database_path, int from_version, int to_version)
{
    const QFileInfo database_file(database_path);
    const QString timestamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
    return database_file.absoluteDir().filePath(QStringLiteral("%1.migration-v%2-to-v%3-%4.bak")
                                                    .arg(database_file.fileName())
                                                    .arg(from_version)
                                                    .arg(to_version)
                                                    .arg(timestamp));
}

bool createMigrationBackup(const QSqlDatabase &database,
                           const QString &database_path,
                           int from_version,
                           int to_version,
                           QString *backup_path,
                           QString *error_message = nullptr)
{
    if (database_path.isEmpty() || database_path == QStringLiteral(":memory:")) {
        return true;
    }

    const QFileInfo database_file(database_path);
    if (!database_file.exists() || !database_file.isFile()) {
        return true;
    }

    // Best-effort checkpoint before copying. This is harmless for the default rollback-journal mode.
    QSqlQuery checkpoint_query(database);
    checkpoint_query.exec(QStringLiteral("PRAGMA wal_checkpoint(FULL)"));

    const QString destination = migrationBackupPath(database_path, from_version, to_version);
    if (!QFile::copy(database_path, destination)) {
        setError(error_message, QStringLiteral("Could not create migration backup: %1").arg(destination));
        return false;
    }

    if (backup_path != nullptr) {
        *backup_path = destination;
    }
    return true;
}

bool applyMigration001(const QSqlDatabase &database, QString *error_message)
{
    return executeSql(database,
                      QStringLiteral("CREATE TABLE IF NOT EXISTS app_metadata ("
                                     "key TEXT PRIMARY KEY, "
                                     "value TEXT NOT NULL)"),
                      error_message)
        && executeSql(database,
                      QStringLiteral("CREATE TABLE IF NOT EXISTS schema_migrations ("
                                     "version INTEGER PRIMARY KEY, "
                                     "name TEXT NOT NULL, "
                                     "applied_at TEXT NOT NULL)"),
                      error_message)
        && executeSql(database,
                      QStringLiteral("CREATE TABLE IF NOT EXISTS prompt_nodes ("
                                     "id TEXT PRIMARY KEY, "
                                     "parent_id TEXT NULL REFERENCES prompt_nodes(id) ON DELETE CASCADE, "
                                     "title TEXT NOT NULL, "
                                     "body TEXT NOT NULL, "
                                     "description TEXT NOT NULL DEFAULT '', "
                                     "tags TEXT NOT NULL DEFAULT '', "
                                     "sort_order INTEGER NOT NULL DEFAULT 0, "
                                     "created_at TEXT NOT NULL, "
                                     "updated_at TEXT NOT NULL)"),
                      error_message)
        && setMetadataValue(database, QStringLiteral("app_id"), QStringLiteral("com.promout.app"), error_message)
        && setMetadataValue(database, QStringLiteral("database_format"), QStringLiteral("promout-sqlite"), error_message);
}

bool applyMigration002(const QSqlDatabase &database, QString *error_message)
{
    return ensureColumn(database,
                        QStringLiteral("prompt_nodes"),
                        QStringLiteral("map_x"),
                        QStringLiteral("ALTER TABLE prompt_nodes ADD COLUMN map_x INTEGER NOT NULL DEFAULT -1"),
                        error_message)
        && ensureColumn(database,
                        QStringLiteral("prompt_nodes"),
                        QStringLiteral("map_y"),
                        QStringLiteral("ALTER TABLE prompt_nodes ADD COLUMN map_y INTEGER NOT NULL DEFAULT -1"),
                        error_message)
        && executeSql(database,
                      QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_nodes_parent_sort "
                                     "ON prompt_nodes(parent_id, sort_order, title)"),
                      error_message)
        && executeSql(database,
                      QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_nodes_updated_at "
                                     "ON prompt_nodes(updated_at)"),
                      error_message);
}

bool applyMigration003(const QSqlDatabase &database, QString *error_message)
{
    return setMetadataValue(database, QStringLiteral("schema_target"), QString::number(PromptDatabaseMigrator::kTargetSchemaVersion), error_message)
        && setMetadataValue(database, QStringLiteral("schema_notes"), QStringLiteral("v3: migration tracking and app metadata"), error_message);
}



bool applyMigration004(const QSqlDatabase &database, QString *error_message)
{
    return ensureColumn(database,
                        QStringLiteral("prompt_nodes"),
                        QStringLiteral("deleted_at"),
                        QStringLiteral("ALTER TABLE prompt_nodes ADD COLUMN deleted_at TEXT NULL"),
                        error_message)
        && executeSql(database,
                      QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_nodes_deleted_at "
                                     "ON prompt_nodes(deleted_at)"),
                      error_message)
        && executeSql(database,
                      QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_nodes_parent_deleted_sort "
                                     "ON prompt_nodes(parent_id, deleted_at, sort_order, title)"),
                      error_message)
        && setMetadataValue(database, QStringLiteral("schema_notes"), QStringLiteral("v4: soft delete trash support"), error_message);
}


bool applyMigration005(const QSqlDatabase &database, QString *error_message)
{
    return executeSql(database,
                      QStringLiteral("CREATE TABLE IF NOT EXISTS prompt_revisions ("
                                     "id TEXT PRIMARY KEY, "
                                     "prompt_id TEXT NOT NULL REFERENCES prompt_nodes(id) ON DELETE CASCADE, "
                                     "title TEXT NOT NULL, "
                                     "body TEXT NOT NULL, "
                                     "description TEXT NOT NULL DEFAULT '', "
                                     "tags TEXT NOT NULL DEFAULT '', "
                                     "created_at TEXT NOT NULL, "
                                     "change_summary TEXT NOT NULL DEFAULT '')"),
                      error_message)
        && executeSql(database,
                      QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_revisions_prompt_created "
                                     "ON prompt_revisions(prompt_id, created_at DESC)"),
                      error_message)
        && setMetadataValue(database, QStringLiteral("schema_notes"), QStringLiteral("v5: prompt revision history"), error_message);
}

bool applyMigration(const QSqlDatabase &database, int version, QString *name, QString *error_message)
{
    switch (version) {
    case 1:
        *name = QStringLiteral("initial prompt_nodes schema and migration metadata");
        return applyMigration001(database, error_message);
    case 2:
        *name = QStringLiteral("persist overview map positions and prompt indexes");
        return applyMigration002(database, error_message);
    case 3:
        *name = QStringLiteral("record current schema target metadata");
        return applyMigration003(database, error_message);
    case 4:
        *name = QStringLiteral("add soft delete trash metadata");
        return applyMigration004(database, error_message);
    case 5:
        *name = QStringLiteral("add prompt revision history");
        return applyMigration005(database, error_message);
    default:
        setError(error_message, QStringLiteral("Unknown Promout database migration version: %1").arg(version));
        return false;
    }
}
} // namespace

bool PromptDatabaseMigrator::migrate(QSqlDatabase database,
                                     const QString &database_path,
                                     MigrationResult *result,
                                     QString *error_message)
{
    if (!database.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    if (!executeSql(database, QStringLiteral("PRAGMA foreign_keys = ON"), error_message)) {
        return false;
    }

    QString local_error;
    const bool existing_promout_schema = hasExistingPromoutSchema(database, &local_error);
    if (!local_error.isEmpty()) {
        setError(error_message, local_error);
        return false;
    }

    const int previous_version = storedSchemaVersion(database, error_message);
    if (previous_version < 0) {
        return false;
    }
    if (previous_version > kTargetSchemaVersion) {
        setError(error_message,
                 QStringLiteral("Database schema version %1 is newer than this Promout build supports (%2).")
                     .arg(previous_version)
                     .arg(kTargetSchemaVersion));
        return false;
    }

    MigrationResult local_result;
    local_result.previous_version = previous_version;
    local_result.current_version = previous_version;

    if (previous_version == kTargetSchemaVersion) {
        if (result != nullptr) {
            *result = local_result;
        }
        return true;
    }

    if (existing_promout_schema) {
        QString backup_path;
        if (!createMigrationBackup(database, database_path, previous_version, kTargetSchemaVersion, &backup_path, error_message)) {
            return false;
        }
        local_result.backup_path = backup_path;
    }

    if (!database.transaction()) {
        setError(error_message, database.lastError().text());
        return false;
    }

    for (int version = previous_version + 1; version <= kTargetSchemaVersion; ++version) {
        QString migration_name;
        if (!applyMigration(database, version, &migration_name, error_message)
            || !recordMigration(database, version, migration_name, error_message)) {
            database.rollback();
            local_result.current_version = version - 1;
            if (result != nullptr) {
                *result = local_result;
            }
            return false;
        }
        local_result.current_version = version;
    }

    if (!database.commit()) {
        setError(error_message, database.lastError().text());
        database.rollback();
        if (result != nullptr) {
            *result = local_result;
        }
        return false;
    }

    local_result.migrated = true;
    if (result != nullptr) {
        *result = local_result;
    }
    return true;
}

int PromptDatabaseMigrator::schemaVersion(const QSqlDatabase &database, QString *error_message)
{
    if (!database.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return -1;
    }
    return storedSchemaVersion(database, error_message);
}
