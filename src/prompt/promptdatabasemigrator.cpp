#include "prompt/promptdatabasemigrator.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPair>
#include <QSqlError>
#include <QSet>
#include <QSqlQuery>
#include <QStringList>
#include <QVector>
#include <QUuid>
#include <QVariant>

#include <algorithm>
#include <optional>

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


QString normalizeTagName(QString tag)
{
    tag = tag.trimmed();
    while (tag.startsWith(QLatin1Char('#'))) {
        tag.remove(0, 1);
        tag = tag.trimmed();
    }
    return tag.simplified();
}

QString nonNullSqlText(QString value)
{
    if (value.isNull()) {
        return QStringLiteral("");
    }
    return value;
}

QString tagCsvForStorage(const QStringList &tag_names)
{
    return nonNullSqlText(tag_names.join(QLatin1Char(',')));
}

QStringList normalizedTagsFromCsv(const QString &tags)
{
    QStringList normalized;
    QSet<QString> seen;
    for (QString tag : tags.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        tag = normalizeTagName(tag);
        const QString key = tag.toCaseFolded();
        if (tag.isEmpty() || seen.contains(key)) {
            continue;
        }
        seen.insert(key);
        normalized.push_back(tag);
    }
    std::sort(normalized.begin(), normalized.end(), [](const QString &left, const QString &right) {
        const int folded_compare = QString::localeAwareCompare(left.toCaseFolded(), right.toCaseFolded());
        if (folded_compare != 0) {
            return folded_compare < 0;
        }
        return QString::localeAwareCompare(left, right) < 0;
    });
    return normalized;
}

std::optional<QString> ensureTag(const QSqlDatabase &database, const QString &name, QString *error_message = nullptr)
{
    const QString normalized_name = normalizeTagName(name);
    const QString normalized_key = normalized_name.toCaseFolded();
    if (normalized_name.isEmpty()) {
        setError(error_message, QStringLiteral("Tag name is empty."));
        return std::nullopt;
    }

    QSqlQuery select_query(database);
    select_query.prepare(QStringLiteral("SELECT id FROM tags WHERE normalized_name = :normalized_name"));
    select_query.bindValue(QStringLiteral(":normalized_name"), normalized_key);
    if (!select_query.exec()) {
        setError(error_message, select_query.lastError().text());
        return std::nullopt;
    }
    if (select_query.next()) {
        return select_query.value(0).toString();
    }

    QSqlQuery insert_query(database);
    insert_query.prepare(QStringLiteral("INSERT INTO tags(id, name, normalized_name, created_at, updated_at) "
                                        "VALUES(:id, :name, :normalized_name, :created_at, :updated_at)"));
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString timestamp = nowUtcIso();
    insert_query.bindValue(QStringLiteral(":id"), id);
    insert_query.bindValue(QStringLiteral(":name"), normalized_name);
    insert_query.bindValue(QStringLiteral(":normalized_name"), normalized_key);
    insert_query.bindValue(QStringLiteral(":created_at"), timestamp);
    insert_query.bindValue(QStringLiteral(":updated_at"), timestamp);
    if (!insert_query.exec()) {
        setError(error_message, insert_query.lastError().text());
        return std::nullopt;
    }
    return id;
}

bool migratePromptTags(const QSqlDatabase &database, const QString &prompt_id, const QString &legacy_tags, QString *error_message = nullptr)
{
    QSqlQuery delete_query(database);
    delete_query.prepare(QStringLiteral("DELETE FROM prompt_tags WHERE prompt_id = :prompt_id"));
    delete_query.bindValue(QStringLiteral(":prompt_id"), prompt_id);
    if (!delete_query.exec()) {
        setError(error_message, delete_query.lastError().text());
        return false;
    }

    const QStringList tag_names = normalizedTagsFromCsv(legacy_tags);
    for (const QString &tag_name : tag_names) {
        const auto tag_id = ensureTag(database, tag_name, error_message);
        if (!tag_id.has_value()) {
            return false;
        }

        QSqlQuery link_query(database);
        link_query.prepare(QStringLiteral("INSERT OR IGNORE INTO prompt_tags(prompt_id, tag_id) VALUES(:prompt_id, :tag_id)"));
        link_query.bindValue(QStringLiteral(":prompt_id"), prompt_id);
        link_query.bindValue(QStringLiteral(":tag_id"), *tag_id);
        if (!link_query.exec()) {
            setError(error_message, link_query.lastError().text());
            return false;
        }
    }

    QSqlQuery cache_query(database);
    cache_query.prepare(QStringLiteral("UPDATE prompt_nodes SET tags = :tags WHERE id = :id"));
    cache_query.bindValue(QStringLiteral(":tags"), tagCsvForStorage(tag_names));
    cache_query.bindValue(QStringLiteral(":id"), prompt_id);
    if (!cache_query.exec()) {
        setError(error_message, cache_query.lastError().text());
        return false;
    }
    return true;
}

bool sqliteFts5Available(const QSqlDatabase &database)
{
    QSqlQuery cleanup_query(database);
    cleanup_query.exec(QStringLiteral("DROP TABLE IF EXISTS temp.promout_fts5_probe"));

    QSqlQuery create_query(database);
    if (!create_query.exec(QStringLiteral("CREATE VIRTUAL TABLE temp.promout_fts5_probe USING fts5(value)"))) {
        return false;
    }

    QSqlQuery drop_query(database);
    drop_query.exec(QStringLiteral("DROP TABLE IF EXISTS temp.promout_fts5_probe"));
    return true;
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


bool applyMigration006(const QSqlDatabase &database, QString *error_message)
{
    if (!sqliteFts5Available(database)) {
        return setMetadataValue(database, QStringLiteral("fts5_available"), QStringLiteral("false"), error_message)
            && setMetadataValue(database, QStringLiteral("schema_notes"), QStringLiteral("v6: FTS5 full-text search unavailable; SQL fallback enabled"), error_message);
    }

    return executeSql(database,
                      QStringLiteral("CREATE VIRTUAL TABLE IF NOT EXISTS prompt_nodes_fts "
                                     "USING fts5(prompt_id UNINDEXED, title, body, description, tags, tokenize='unicode61')"),
                      error_message)
        && executeSql(database, QStringLiteral("DROP TRIGGER IF EXISTS prompt_nodes_fts_ai"), error_message)
        && executeSql(database, QStringLiteral("DROP TRIGGER IF EXISTS prompt_nodes_fts_au"), error_message)
        && executeSql(database, QStringLiteral("DROP TRIGGER IF EXISTS prompt_nodes_fts_ad"), error_message)
        && executeSql(database,
                      QStringLiteral("CREATE TRIGGER prompt_nodes_fts_ai AFTER INSERT ON prompt_nodes "
                                     "WHEN new.deleted_at IS NULL BEGIN "
                                     "INSERT INTO prompt_nodes_fts(prompt_id, title, body, description, tags) "
                                     "VALUES (new.id, new.title, new.body, new.description, new.tags); "
                                     "END"),
                      error_message)
        && executeSql(database,
                      QStringLiteral("CREATE TRIGGER prompt_nodes_fts_au AFTER UPDATE OF title, body, description, tags, deleted_at ON prompt_nodes "
                                     "BEGIN "
                                     "DELETE FROM prompt_nodes_fts WHERE prompt_id = old.id; "
                                     "INSERT INTO prompt_nodes_fts(prompt_id, title, body, description, tags) "
                                     "SELECT new.id, new.title, new.body, new.description, new.tags WHERE new.deleted_at IS NULL; "
                                     "END"),
                      error_message)
        && executeSql(database,
                      QStringLiteral("CREATE TRIGGER prompt_nodes_fts_ad AFTER DELETE ON prompt_nodes "
                                     "BEGIN "
                                     "DELETE FROM prompt_nodes_fts WHERE prompt_id = old.id; "
                                     "END"),
                      error_message)
        && executeSql(database, QStringLiteral("DELETE FROM prompt_nodes_fts"), error_message)
        && executeSql(database,
                      QStringLiteral("INSERT INTO prompt_nodes_fts(prompt_id, title, body, description, tags) "
                                     "SELECT id, title, body, description, tags FROM prompt_nodes WHERE deleted_at IS NULL"),
                      error_message)
        && setMetadataValue(database, QStringLiteral("fts5_available"), QStringLiteral("true"), error_message)
        && setMetadataValue(database, QStringLiteral("schema_notes"), QStringLiteral("v6: SQLite FTS5 prompt search index"), error_message);
}

bool applyMigration007(const QSqlDatabase &database, QString *error_message)
{
    if (!executeSql(database,
                    QStringLiteral("CREATE TABLE IF NOT EXISTS tags ("
                                   "id TEXT PRIMARY KEY, "
                                   "name TEXT NOT NULL, "
                                   "normalized_name TEXT NOT NULL UNIQUE, "
                                   "created_at TEXT NOT NULL, "
                                   "updated_at TEXT NOT NULL)"),
                    error_message)
        || !executeSql(database,
                      QStringLiteral("CREATE TABLE IF NOT EXISTS prompt_tags ("
                                     "prompt_id TEXT NOT NULL REFERENCES prompt_nodes(id) ON DELETE CASCADE, "
                                     "tag_id TEXT NOT NULL REFERENCES tags(id) ON DELETE CASCADE, "
                                     "PRIMARY KEY(prompt_id, tag_id))"),
                      error_message)
        || !executeSql(database,
                      QStringLiteral("CREATE INDEX IF NOT EXISTS idx_tags_normalized_name "
                                     "ON tags(normalized_name)"),
                      error_message)
        || !executeSql(database,
                      QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_tags_tag_prompt "
                                     "ON prompt_tags(tag_id, prompt_id)"),
                      error_message)
        || !executeSql(database,
                      QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_tags_prompt_tag "
                                     "ON prompt_tags(prompt_id, tag_id)"),
                      error_message)) {
        return false;
    }

    QSqlQuery node_query(database);
    node_query.setForwardOnly(true);
    if (!node_query.exec(QStringLiteral("SELECT id, tags FROM prompt_nodes ORDER BY id"))) {
        setError(error_message, node_query.lastError().text());
        return false;
    }

    QVector<QPair<QString, QString>> prompts;
    while (node_query.next()) {
        prompts.push_back({node_query.value(0).toString(), node_query.value(1).toString()});
    }
    node_query.finish();

    for (const auto &prompt : prompts) {
        if (!migratePromptTags(database, prompt.first, prompt.second, error_message)) {
            return false;
        }
    }

    return setMetadataValue(database, QStringLiteral("schema_notes"), QStringLiteral("v7: normalized prompt tags with legacy tag cache"), error_message);
}


bool applyMigration008(const QSqlDatabase &database, QString *error_message)
{
    return executeSql(database,
                      QStringLiteral("CREATE TABLE IF NOT EXISTS prompt_links ("
                                     "alias_prompt_id TEXT PRIMARY KEY REFERENCES prompt_nodes(id) ON DELETE CASCADE, "
                                     "target_prompt_id TEXT NOT NULL REFERENCES prompt_nodes(id) ON DELETE RESTRICT, "
                                     "created_at TEXT NOT NULL, "
                                     "updated_at TEXT NOT NULL, "
                                     "CHECK(alias_prompt_id <> target_prompt_id))"),
                      error_message)
        && executeSql(database,
                      QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_links_target "
                                     "ON prompt_links(target_prompt_id)"),
                      error_message)
        && setMetadataValue(database, QStringLiteral("schema_notes"), QStringLiteral("v8: true prompt alias/reference links"), error_message);
}

bool applyMigration009(const QSqlDatabase &database, QString *error_message)
{
    return executeSql(database,
                      QStringLiteral("CREATE TABLE IF NOT EXISTS prompt_usage_events ("
                                     "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                                     "prompt_id TEXT NOT NULL REFERENCES prompt_nodes(id) ON DELETE CASCADE, "
                                     "action TEXT NOT NULL, "
                                     "text_chars INTEGER NOT NULL DEFAULT 0, "
                                     "estimated_tokens INTEGER NOT NULL DEFAULT 0, "
                                     "created_at TEXT NOT NULL)"),
                      error_message)
        && executeSql(database,
                      QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_usage_events_created "
                                     "ON prompt_usage_events(created_at DESC)"),
                      error_message)
        && executeSql(database,
                      QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_usage_events_prompt "
                                     "ON prompt_usage_events(prompt_id, created_at DESC)"),
                      error_message)
        && setMetadataValue(database, QStringLiteral("schema_notes"), QStringLiteral("v9: prompt usage event analytics"), error_message);
}

bool applyMigration010(const QSqlDatabase &database, QString *error_message)
{
    if (!executeSql(database,
                    QStringLiteral("CREATE TABLE IF NOT EXISTS prompt_usage_daily ("
                                   "event_date TEXT NOT NULL, "
                                   "prompt_id TEXT NOT NULL REFERENCES prompt_nodes(id) ON DELETE CASCADE, "
                                   "action TEXT NOT NULL, "
                                   "uses INTEGER NOT NULL DEFAULT 0, "
                                   "text_chars INTEGER NOT NULL DEFAULT 0, "
                                   "estimated_tokens INTEGER NOT NULL DEFAULT 0, "
                                   "PRIMARY KEY(event_date, prompt_id, action))"),
                    error_message)
        || !executeSql(database,
                       QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_usage_daily_prompt "
                                      "ON prompt_usage_daily(prompt_id, event_date DESC)"),
                       error_message)
        || !executeSql(database,
                       QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_usage_daily_date "
                                      "ON prompt_usage_daily(event_date DESC)"),
                       error_message)
        || !executeSql(database,
                       QStringLiteral("CREATE TABLE IF NOT EXISTS prompt_usage_totals ("
                                      "singleton_id INTEGER PRIMARY KEY CHECK(singleton_id = 1), "
                                      "uses INTEGER NOT NULL DEFAULT 0, "
                                      "text_chars INTEGER NOT NULL DEFAULT 0, "
                                      "estimated_tokens INTEGER NOT NULL DEFAULT 0)"),
                       error_message)) {
        return false;
    }

    if (!executeSql(database, QStringLiteral("DELETE FROM prompt_usage_daily"), error_message)
        || !executeSql(database,
                       QStringLiteral("INSERT INTO prompt_usage_daily(event_date, prompt_id, action, uses, text_chars, estimated_tokens) "
                                      "SELECT substr(created_at, 1, 10), prompt_id, action, COUNT(*), "
                                      "COALESCE(SUM(text_chars), 0), COALESCE(SUM(estimated_tokens), 0) "
                                      "FROM prompt_usage_events "
                                      "GROUP BY substr(created_at, 1, 10), prompt_id, action"),
                       error_message)
        || !executeSql(database,
                       QStringLiteral("INSERT INTO prompt_usage_totals(singleton_id, uses, text_chars, estimated_tokens) "
                                      "VALUES(1, 0, 0, 0) "
                                      "ON CONFLICT(singleton_id) DO NOTHING"),
                       error_message)
        || !executeSql(database,
                       QStringLiteral("UPDATE prompt_usage_totals "
                                      "SET uses = COALESCE((SELECT SUM(uses) FROM prompt_usage_daily), 0), "
                                      "text_chars = COALESCE((SELECT SUM(text_chars) FROM prompt_usage_daily), 0), "
                                      "estimated_tokens = COALESCE((SELECT SUM(estimated_tokens) FROM prompt_usage_daily), 0) "
                                      "WHERE singleton_id = 1"),
                       error_message)) {
        return false;
    }

    return setMetadataValue(database, QStringLiteral("schema_notes"), QStringLiteral("v10: persisted usage rollups for analytics"), error_message);
}

bool applyMigration011(const QSqlDatabase &database, QString *error_message)
{
    return executeSql(database,
                      QStringLiteral("ALTER TABLE prompt_nodes ADD COLUMN is_locked INTEGER NOT NULL DEFAULT 0"),
                      error_message)
        && executeSql(database,
                      QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_nodes_locked "
                                     "ON prompt_nodes(is_locked)"),
                      error_message)
        && setMetadataValue(database, QStringLiteral("schema_notes"), QStringLiteral("v11: persist prompt lock state"), error_message);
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
    case 6:
        *name = QStringLiteral("add optional SQLite FTS5 prompt search index");
        return applyMigration006(database, error_message);
    case 7:
        *name = QStringLiteral("add normalized prompt tag tables");
        return applyMigration007(database, error_message);
    case 8:
        *name = QStringLiteral("add true prompt reference links");
        return applyMigration008(database, error_message);
    case 9:
        *name = QStringLiteral("add prompt usage event analytics");
        return applyMigration009(database, error_message);
    case 10:
        *name = QStringLiteral("add usage rollup materialization");
        return applyMigration010(database, error_message);
    case 11:
        *name = QStringLiteral("persist prompt lock state");
        return applyMigration011(database, error_message);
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
