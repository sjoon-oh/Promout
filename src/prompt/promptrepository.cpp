#include "prompt/promptrepository.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>
#include <QVariant>

#include <algorithm>

namespace
{
QString nowUtcIso()
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}

PromptNode promptNodeFromQuery(const QSqlQuery &query)
{
    PromptNode node;
    node.id = query.value(0).toString();
    node.parent_id = query.value(1).toString();
    node.title = query.value(2).toString();
    node.body = query.value(3).toString();
    node.description = query.value(4).toString();
    node.tags = query.value(5).toString();
    node.sort_order = query.value(6).toInt();
    node.map_x = query.value(7).toInt();
    node.map_y = query.value(8).toInt();
    node.created_at = query.value(9).toString();
    node.updated_at = query.value(10).toString();
    return node;
}

void setError(QString *error_message, const QString &message)
{
    if (error_message != nullptr) {
        *error_message = message;
    }
}
} // namespace

bool PromptRepository::open(const QString &database_path, QString *error_message)
{
    const QString path = database_path.isEmpty() ? defaultDatabasePath() : database_path;
    return database_manager_.open(path, error_message);
}

void PromptRepository::close()
{
    database_manager_.close();
}

bool PromptRepository::initializeSchema(QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    return executeSql(QStringLiteral("PRAGMA foreign_keys = ON"), error_message)
        && executeSql(QStringLiteral("CREATE TABLE IF NOT EXISTS prompt_nodes ("
                                     "id TEXT PRIMARY KEY, "
                                     "parent_id TEXT NULL REFERENCES prompt_nodes(id) ON DELETE CASCADE, "
                                     "title TEXT NOT NULL, "
                                     "body TEXT NOT NULL, "
                                     "description TEXT NOT NULL DEFAULT '', "
                                     "tags TEXT NOT NULL DEFAULT '', "
                                     "sort_order INTEGER NOT NULL DEFAULT 0, "
                                     "map_x INTEGER NOT NULL DEFAULT -1, "
                                     "map_y INTEGER NOT NULL DEFAULT -1, "
                                     "created_at TEXT NOT NULL, "
                                     "updated_at TEXT NOT NULL)"),
                      error_message)
        && ensureColumn(QStringLiteral("prompt_nodes"),
                        QStringLiteral("map_x"),
                        QStringLiteral("ALTER TABLE prompt_nodes ADD COLUMN map_x INTEGER NOT NULL DEFAULT -1"),
                        error_message)
        && ensureColumn(QStringLiteral("prompt_nodes"),
                        QStringLiteral("map_y"),
                        QStringLiteral("ALTER TABLE prompt_nodes ADD COLUMN map_y INTEGER NOT NULL DEFAULT -1"),
                        error_message)
        && executeSql(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_nodes_parent_sort "
                                     "ON prompt_nodes(parent_id, sort_order, title)"),
                      error_message)
        && executeSql(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_prompt_nodes_updated_at "
                                     "ON prompt_nodes(updated_at)"),
                      error_message);
}

bool PromptRepository::seedIfEmpty(QString *error_message)
{
    const int count = nodeCount(error_message);
    if (count < 0) {
        return false;
    }
    if (count > 0) {
        return true;
    }

    auto general = createNode(QString(),
                              QStringLiteral("General Prompt"),
                              QStringLiteral("You are helping me complete the following task.\n\nTask:\n{{task}}\n\nConstraints:\n{{constraints}}"),
                              QStringLiteral("A reusable starter prompt for general LLM tasks."),
                              QStringLiteral("general,template"),
                              error_message);
    if (!general.has_value()) {
        return false;
    }

    auto coding = createNode(general->id,
                             QStringLiteral("Coding Prompt"),
                             QStringLiteral("You are helping me write maintainable code. Prioritize correctness, clear ownership, error handling, and practical validation steps."),
                             QStringLiteral("A branch specialized for coding and software engineering tasks."),
                             QStringLiteral("coding,engineering"),
                             error_message);
    if (!coding.has_value()) {
        return false;
    }

    auto debugging = createNode(coding->id,
                                QStringLiteral("Debugging Prompt"),
                                QStringLiteral("Analyze the bug by identifying the root cause first, then propose a minimal fix, validation steps, and remaining risks."),
                                QStringLiteral("A coding variant focused on debugging workflow."),
                                QStringLiteral("coding,debugging"),
                                error_message);
    if (!debugging.has_value()) {
        return false;
    }

    auto research = createNode(QString(),
                               QStringLiteral("Research Paper Analysis"),
                               QStringLiteral("Ground the answer in the paper. Separate what the paper states, what follows from reasoning, and what is uncertain."),
                               QStringLiteral("A root prompt for source-grounded research paper analysis."),
                               QStringLiteral("research,analysis"),
                               error_message);
    return research.has_value();
}

QVector<PromptNode> PromptRepository::loadNodes(QString *error_message) const
{
    QVector<PromptNode> nodes;
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return nodes;
    }

    QSqlQuery query(database_manager_.database());
    query.setForwardOnly(true);
    if (!query.exec(QStringLiteral("SELECT id, parent_id, title, body, description, tags, sort_order, map_x, map_y, created_at, updated_at "
                                   "FROM prompt_nodes "
                                   "ORDER BY COALESCE(parent_id, ''), sort_order, lower(title)"))) {
        setError(error_message, query.lastError().text());
        return nodes;
    }

    while (query.next()) {
        nodes.push_back(promptNodeFromQuery(query));
    }
    return nodes;
}

int PromptRepository::nodeCount(QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return -1;
    }

    QSqlQuery query(database_manager_.database());
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM prompt_nodes"))) {
        setError(error_message, query.lastError().text());
        return -1;
    }

    if (!query.next()) {
        setError(error_message, QStringLiteral("Could not read prompt count."));
        return -1;
    }

    return query.value(0).toInt();
}

std::optional<PromptNode> PromptRepository::createNode(const QString &parent_id,
                                                       const QString &title,
                                                       const QString &body,
                                                       const QString &description,
                                                       const QString &tags,
                                                       QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return std::nullopt;
    }

    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString timestamp = nowUtcIso();
    const int sort_order = nextSortOrder(parent_id, error_message);
    if (sort_order < 0) {
        return std::nullopt;
    }

    const QString sql = parent_id.isEmpty()
        ? QStringLiteral("INSERT INTO prompt_nodes "
                         "(id, parent_id, title, body, description, tags, sort_order, map_x, map_y, created_at, updated_at) "
                         "VALUES (:id, NULL, :title, :body, :description, :tags, :sort_order, -1, -1, :created_at, :updated_at)")
        : QStringLiteral("INSERT INTO prompt_nodes "
                         "(id, parent_id, title, body, description, tags, sort_order, map_x, map_y, created_at, updated_at) "
                         "VALUES (:id, :parent_id, :title, :body, :description, :tags, :sort_order, -1, -1, :created_at, :updated_at)");

    QSqlQuery query(database_manager_.database());
    query.prepare(sql);
    query.bindValue(QStringLiteral(":id"), id);
    if (!parent_id.isEmpty()) {
        query.bindValue(QStringLiteral(":parent_id"), parent_id);
    }
    query.bindValue(QStringLiteral(":title"), title.trimmed().isEmpty() ? QStringLiteral("Untitled prompt") : title.trimmed());
    query.bindValue(QStringLiteral(":body"), body);
    query.bindValue(QStringLiteral(":description"), description);
    query.bindValue(QStringLiteral(":tags"), tags);
    query.bindValue(QStringLiteral(":sort_order"), sort_order);
    query.bindValue(QStringLiteral(":created_at"), timestamp);
    query.bindValue(QStringLiteral(":updated_at"), timestamp);

    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return std::nullopt;
    }

    PromptNode node;
    node.id = id;
    node.parent_id = parent_id;
    node.title = title.trimmed().isEmpty() ? QStringLiteral("Untitled prompt") : title.trimmed();
    node.body = body;
    node.description = description;
    node.tags = tags;
    node.sort_order = sort_order;
    node.map_x = -1;
    node.map_y = -1;
    node.created_at = timestamp;
    node.updated_at = timestamp;
    return node;
}

bool PromptRepository::updateNode(const QString &id,
                                  const QString &title,
                                  const QString &body,
                                  const QString &description,
                                  const QString &tags,
                                  QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("UPDATE prompt_nodes "
                                 "SET title = :title, body = :body, description = :description, tags = :tags, updated_at = :updated_at "
                                 "WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), id);
    query.bindValue(QStringLiteral(":title"), title.trimmed().isEmpty() ? QStringLiteral("Untitled prompt") : title.trimmed());
    query.bindValue(QStringLiteral(":body"), body);
    query.bindValue(QStringLiteral(":description"), description);
    query.bindValue(QStringLiteral(":tags"), tags);
    query.bindValue(QStringLiteral(":updated_at"), nowUtcIso());

    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }

    if (query.numRowsAffected() == 0) {
        setError(error_message, QStringLiteral("Prompt node does not exist: %1").arg(id));
        return false;
    }

    return true;
}


bool PromptRepository::updateNodeParent(const QString &id, const QString &parent_id, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    const int sort_order = nextSortOrder(parent_id, error_message);
    if (sort_order < 0) {
        return false;
    }

    QSqlQuery query(database_manager_.database());
    if (parent_id.isEmpty()) {
        query.prepare(QStringLiteral("UPDATE prompt_nodes "
                                     "SET parent_id = NULL, sort_order = :sort_order, updated_at = :updated_at "
                                     "WHERE id = :id"));
    } else {
        query.prepare(QStringLiteral("UPDATE prompt_nodes "
                                     "SET parent_id = :parent_id, sort_order = :sort_order, updated_at = :updated_at "
                                     "WHERE id = :id"));
        query.bindValue(QStringLiteral(":parent_id"), parent_id);
    }
    query.bindValue(QStringLiteral(":id"), id);
    query.bindValue(QStringLiteral(":sort_order"), sort_order);
    query.bindValue(QStringLiteral(":updated_at"), nowUtcIso());

    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }

    if (query.numRowsAffected() == 0) {
        setError(error_message, QStringLiteral("Prompt node does not exist: %1").arg(id));
        return false;
    }

    return true;
}

bool PromptRepository::updateNodeMapPosition(const QString &id, int map_x, int map_y, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("UPDATE prompt_nodes "
                                 "SET map_x = :map_x, map_y = :map_y, updated_at = :updated_at "
                                 "WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), id);
    query.bindValue(QStringLiteral(":map_x"), std::max(-1, map_x));
    query.bindValue(QStringLiteral(":map_y"), std::max(-1, map_y));
    query.bindValue(QStringLiteral(":updated_at"), nowUtcIso());

    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }

    if (query.numRowsAffected() == 0) {
        setError(error_message, QStringLiteral("Prompt node does not exist: %1").arg(id));
        return false;
    }

    return true;
}

bool PromptRepository::clearAllNodeMapPositions(QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("UPDATE prompt_nodes "
                                 "SET map_x = -1, map_y = -1, updated_at = :updated_at"));
    query.bindValue(QStringLiteral(":updated_at"), nowUtcIso());

    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }

    return true;
}

bool PromptRepository::removeNode(const QString &id, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("DELETE FROM prompt_nodes WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }

    return true;
}

QString PromptRepository::databasePath() const
{
    return database_manager_.databasePath();
}

bool PromptRepository::exportDatabaseToFile(const QString &destination_path, QString *error_message) const
{
    const QString source_path = databasePath();
    if (source_path.isEmpty() || !QFileInfo::exists(source_path)) {
        setError(error_message, QStringLiteral("Current database file does not exist."));
        return false;
    }

    const QFileInfo destination_file(destination_path);
    const QDir destination_dir = destination_file.absoluteDir();
    if (!destination_dir.exists() && !QDir().mkpath(destination_dir.absolutePath())) {
        setError(error_message, QStringLiteral("Could not create export directory: %1").arg(destination_dir.absolutePath()));
        return false;
    }

    if (QFileInfo::exists(destination_path) && !QFile::remove(destination_path)) {
        setError(error_message, QStringLiteral("Could not replace existing file: %1").arg(destination_path));
        return false;
    }

    if (!QFile::copy(source_path, destination_path)) {
        setError(error_message, QStringLiteral("Could not copy database to: %1").arg(destination_path));
        return false;
    }

    return true;
}

bool PromptRepository::replaceDatabaseWithFile(const QString &source_path, QString *error_message)
{
    const QFileInfo source_file(source_path);
    if (!source_file.exists() || !source_file.isFile()) {
        setError(error_message, QStringLiteral("Import source file does not exist: %1").arg(source_path));
        return false;
    }

    QString target_path = databasePath();
    if (target_path.isEmpty()) {
        target_path = defaultDatabasePath();
    }

    const QFileInfo target_file(target_path);
    const QDir target_dir = target_file.absoluteDir();
    if (!target_dir.exists() && !QDir().mkpath(target_dir.absolutePath())) {
        setError(error_message, QStringLiteral("Could not create database directory: %1").arg(target_dir.absolutePath()));
        return false;
    }

    const QString backup_path = target_path + QStringLiteral(".backup");
    close();

    if (QFileInfo::exists(backup_path)) {
        QFile::remove(backup_path);
    }

    const bool had_existing_database = QFileInfo::exists(target_path);
    if (had_existing_database && !QFile::rename(target_path, backup_path)) {
        setError(error_message, QStringLiteral("Could not create database backup before import."));
        open(target_path, nullptr);
        return false;
    }

    bool copied = QFile::copy(source_path, target_path);
    if (!copied) {
        if (had_existing_database) {
            QFile::rename(backup_path, target_path);
        }
        open(target_path, nullptr);
        setError(error_message, QStringLiteral("Could not copy imported database file."));
        return false;
    }

    QString reopen_error;
    bool valid = open(target_path, &reopen_error) && initializeSchema(&reopen_error);
    if (valid) {
        const QVector<PromptNode> nodes = loadNodes(&reopen_error);
        valid = reopen_error.isEmpty() || !nodes.isEmpty() || nodeCount(&reopen_error) >= 0;
    }

    if (!valid) {
        close();
        QFile::remove(target_path);
        if (had_existing_database) {
            QFile::rename(backup_path, target_path);
        }
        open(target_path, nullptr);
        setError(error_message, QStringLiteral("Imported database is not a valid Promout SQLite database: %1").arg(reopen_error));
        return false;
    }

    if (had_existing_database) {
        QFile::remove(backup_path);
    }
    return true;
}

QString PromptRepository::defaultDatabasePath() const
{
    QString app_data_path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (app_data_path.isEmpty()) {
        app_data_path = QDir::homePath() + QStringLiteral("/.promout");
    }
    return QDir(app_data_path).filePath(QStringLiteral("promout.sqlite3"));
}

int PromptRepository::nextSortOrder(const QString &parent_id, QString *error_message) const
{
    QSqlQuery query(database_manager_.database());
    if (parent_id.isEmpty()) {
        query.prepare(QStringLiteral("SELECT COALESCE(MAX(sort_order), -1) + 1 FROM prompt_nodes WHERE parent_id IS NULL"));
    } else {
        query.prepare(QStringLiteral("SELECT COALESCE(MAX(sort_order), -1) + 1 FROM prompt_nodes WHERE parent_id = :parent_id"));
        query.bindValue(QStringLiteral(":parent_id"), parent_id);
    }

    if (!query.exec() || !query.next()) {
        setError(error_message, query.lastError().text());
        return -1;
    }

    return query.value(0).toInt();
}

bool PromptRepository::executeSql(const QString &sql, QString *error_message) const
{
    QSqlQuery query(database_manager_.database());
    if (!query.exec(sql)) {
        setError(error_message, query.lastError().text());
        return false;
    }
    return true;
}

bool PromptRepository::columnExists(const QString &table_name, const QString &column_name, QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    QSqlQuery query(database_manager_.database());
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

bool PromptRepository::ensureColumn(const QString &table_name, const QString &column_name, const QString &alter_sql, QString *error_message) const
{
    QString local_error;
    if (columnExists(table_name, column_name, &local_error)) {
        return true;
    }
    if (!local_error.isEmpty()) {
        setError(error_message, local_error);
        return false;
    }
    return executeSql(alter_sql, error_message);
}
