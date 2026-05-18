#include "prompt/promptrepository.h"

#include "prompt/promptdatabasemigrator.h"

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

QString promptNodeSelectList()
{
    return QStringLiteral("id, parent_id, title, body, description, tags, sort_order, map_x, map_y, created_at, updated_at, deleted_at");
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
    node.deleted_at = query.value(11).toString();
    return node;
}

QString promptRevisionSelectList()
{
    return QStringLiteral("id, prompt_id, title, body, description, tags, created_at, change_summary");
}

PromptRevision promptRevisionFromQuery(const QSqlQuery &query)
{
    PromptRevision revision;
    revision.id = query.value(0).toString();
    revision.prompt_id = query.value(1).toString();
    revision.title = query.value(2).toString();
    revision.body = query.value(3).toString();
    revision.description = query.value(4).toString();
    revision.tags = query.value(5).toString();
    revision.created_at = query.value(6).toString();
    revision.change_summary = query.value(7).toString();
    return revision;
}

void setError(QString *error_message, const QString &message)
{
    if (error_message != nullptr) {
        *error_message = message;
    }
}

int countWhere(const QSqlDatabase &database, const QString &sql, QString *error_message)
{
    QSqlQuery query(database);
    if (!query.exec(sql)) {
        setError(error_message, query.lastError().text());
        return -1;
    }
    if (!query.next()) {
        setError(error_message, QStringLiteral("Could not read prompt count."));
        return -1;
    }
    return query.value(0).toInt();
}

QString sqlPlaceholders(int count)
{
    QStringList placeholders;
    placeholders.reserve(count);
    for (int index = 0; index < count; ++index) {
        placeholders.push_back(QStringLiteral("?"));
    }
    return placeholders.join(QStringLiteral(","));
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

    return PromptDatabaseMigrator::migrate(database_manager_.database(), databasePath(), nullptr, error_message);
}

int PromptRepository::schemaVersion(QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return -1;
    }
    return PromptDatabaseMigrator::schemaVersion(database_manager_.database(), error_message);
}

int PromptRepository::targetSchemaVersion()
{
    return PromptDatabaseMigrator::kTargetSchemaVersion;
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

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    auto general = createNode(QString(),
                              QStringLiteral("General Prompt"),
                              QStringLiteral("You are helping me complete the following task.\n\nTask:\n{{task}}\n\nConstraints:\n{{constraints}}"),
                              QStringLiteral("A reusable starter prompt for general LLM tasks."),
                              QStringLiteral("general,template"),
                              error_message);
    if (!general.has_value()) {
        rollbackTransaction();
        return false;
    }

    auto coding = createNode(general->id,
                             QStringLiteral("Coding Prompt"),
                             QStringLiteral("You are helping me write maintainable code. Prioritize correctness, clear ownership, error handling, and practical validation steps."),
                             QStringLiteral("A branch specialized for coding and software engineering tasks."),
                             QStringLiteral("coding,engineering"),
                             error_message);
    if (!coding.has_value()) {
        rollbackTransaction();
        return false;
    }

    auto debugging = createNode(coding->id,
                                QStringLiteral("Debugging Prompt"),
                                QStringLiteral("Analyze the bug by identifying the root cause first, then propose a minimal fix, validation steps, and remaining risks."),
                                QStringLiteral("A coding variant focused on debugging workflow."),
                                QStringLiteral("coding,debugging"),
                                error_message);
    if (!debugging.has_value()) {
        rollbackTransaction();
        return false;
    }

    auto research = createNode(QString(),
                               QStringLiteral("Research Paper Analysis"),
                               QStringLiteral("Ground the answer in the paper. Separate what the paper states, what follows from reasoning, and what is uncertain."),
                               QStringLiteral("A root prompt for source-grounded research paper analysis."),
                               QStringLiteral("research,analysis"),
                               error_message);
    if (!research.has_value()) {
        rollbackTransaction();
        return false;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return false;
    }

    return true;
}

bool PromptRepository::beginTransaction(QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }
    if (!database_manager_.database().transaction()) {
        setError(error_message, database_manager_.database().lastError().text());
        return false;
    }
    return true;
}

bool PromptRepository::commitTransaction(QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }
    if (!database_manager_.database().commit()) {
        setError(error_message, database_manager_.database().lastError().text());
        return false;
    }
    return true;
}

void PromptRepository::rollbackTransaction()
{
    if (database_manager_.isOpen()) {
        database_manager_.database().rollback();
    }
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
    const QString sql = QStringLiteral("SELECT %1 FROM prompt_nodes WHERE deleted_at IS NULL ORDER BY COALESCE(parent_id, ''), sort_order, lower(title)")
                            .arg(promptNodeSelectList());
    if (!query.exec(sql)) {
        setError(error_message, query.lastError().text());
        return nodes;
    }

    while (query.next()) {
        nodes.push_back(promptNodeFromQuery(query));
    }
    return nodes;
}

QVector<PromptNode> PromptRepository::loadTrashedNodes(QString *error_message) const
{
    QVector<PromptNode> nodes;
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return nodes;
    }

    QSqlQuery query(database_manager_.database());
    query.setForwardOnly(true);
    const QString sql = QStringLiteral("SELECT %1 FROM prompt_nodes WHERE deleted_at IS NOT NULL ORDER BY deleted_at DESC, COALESCE(parent_id, ''), sort_order, lower(title)")
                            .arg(promptNodeSelectList());
    if (!query.exec(sql)) {
        setError(error_message, query.lastError().text());
        return nodes;
    }

    while (query.next()) {
        nodes.push_back(promptNodeFromQuery(query));
    }
    return nodes;
}

QVector<PromptRevision> PromptRepository::loadRevisions(const QString &prompt_id, QString *error_message) const
{
    QVector<PromptRevision> revisions;
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return revisions;
    }
    if (prompt_id.isEmpty()) {
        return revisions;
    }

    QSqlQuery query(database_manager_.database());
    query.setForwardOnly(true);
    query.prepare(QStringLiteral("SELECT %1 FROM prompt_revisions "
                                 "WHERE prompt_id = :prompt_id "
                                 "ORDER BY created_at DESC, id DESC")
                      .arg(promptRevisionSelectList()));
    query.bindValue(QStringLiteral(":prompt_id"), prompt_id);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return revisions;
    }

    while (query.next()) {
        revisions.push_back(promptRevisionFromQuery(query));
    }
    return revisions;
}

std::optional<PromptRevision> PromptRepository::loadRevision(const QString &revision_id, QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return std::nullopt;
    }
    if (revision_id.isEmpty()) {
        setError(error_message, QStringLiteral("Revision id is empty."));
        return std::nullopt;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("SELECT %1 FROM prompt_revisions WHERE id = :id").arg(promptRevisionSelectList()));
    query.bindValue(QStringLiteral(":id"), revision_id);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return std::nullopt;
    }
    if (!query.next()) {
        setError(error_message, QStringLiteral("Prompt revision does not exist: %1").arg(revision_id));
        return std::nullopt;
    }
    return promptRevisionFromQuery(query);
}

int PromptRepository::nodeCount(QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return -1;
    }
    return countWhere(database_manager_.database(), QStringLiteral("SELECT COUNT(*) FROM prompt_nodes WHERE deleted_at IS NULL"), error_message);
}

int PromptRepository::trashCount(QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return -1;
    }
    return countWhere(database_manager_.database(), QStringLiteral("SELECT COUNT(*) FROM prompt_nodes WHERE deleted_at IS NOT NULL"), error_message);
}

int PromptRepository::subtreeCount(const QString &id, QString *error_message) const
{
    const QStringList ids = subtreeIds(id, error_message);
    if (id.isEmpty() || ids.isEmpty()) {
        return 0;
    }
    return ids.size();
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
                         "(id, parent_id, title, body, description, tags, sort_order, map_x, map_y, created_at, updated_at, deleted_at) "
                         "VALUES (:id, NULL, :title, :body, :description, :tags, :sort_order, -1, -1, :created_at, :updated_at, NULL)")
        : QStringLiteral("INSERT INTO prompt_nodes "
                         "(id, parent_id, title, body, description, tags, sort_order, map_x, map_y, created_at, updated_at, deleted_at) "
                         "VALUES (:id, :parent_id, :title, :body, :description, :tags, :sort_order, -1, -1, :created_at, :updated_at, NULL)");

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
    node.deleted_at.clear();
    return node;
}

std::optional<PromptNode> PromptRepository::createNodeWithMetadata(const QString &id,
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
                                                                   QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return std::nullopt;
    }

    const QString node_id = id.trimmed().isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : id.trimmed();
    const QString safe_title = title.trimmed().isEmpty() ? QStringLiteral("Untitled prompt") : title.trimmed();
    const QString safe_created_at = created_at.trimmed().isEmpty() ? nowUtcIso() : created_at.trimmed();
    const QString safe_updated_at = updated_at.trimmed().isEmpty() ? safe_created_at : updated_at.trimmed();
    const int safe_sort_order = sort_order < 0 ? nextSortOrder(parent_id, error_message) : sort_order;
    if (safe_sort_order < 0) {
        return std::nullopt;
    }

    const QString sql = parent_id.isEmpty()
        ? QStringLiteral("INSERT INTO prompt_nodes "
                         "(id, parent_id, title, body, description, tags, sort_order, map_x, map_y, created_at, updated_at, deleted_at) "
                         "VALUES (:id, NULL, :title, :body, :description, :tags, :sort_order, :map_x, :map_y, :created_at, :updated_at, NULL)")
        : QStringLiteral("INSERT INTO prompt_nodes "
                         "(id, parent_id, title, body, description, tags, sort_order, map_x, map_y, created_at, updated_at, deleted_at) "
                         "VALUES (:id, :parent_id, :title, :body, :description, :tags, :sort_order, :map_x, :map_y, :created_at, :updated_at, NULL)");

    QSqlQuery query(database_manager_.database());
    query.prepare(sql);
    query.bindValue(QStringLiteral(":id"), node_id);
    if (!parent_id.isEmpty()) {
        query.bindValue(QStringLiteral(":parent_id"), parent_id);
    }
    query.bindValue(QStringLiteral(":title"), safe_title);
    query.bindValue(QStringLiteral(":body"), body);
    query.bindValue(QStringLiteral(":description"), description);
    query.bindValue(QStringLiteral(":tags"), tags);
    query.bindValue(QStringLiteral(":sort_order"), safe_sort_order);
    query.bindValue(QStringLiteral(":map_x"), std::max(-1, map_x));
    query.bindValue(QStringLiteral(":map_y"), std::max(-1, map_y));
    query.bindValue(QStringLiteral(":created_at"), safe_created_at);
    query.bindValue(QStringLiteral(":updated_at"), safe_updated_at);

    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return std::nullopt;
    }

    PromptNode node;
    node.id = node_id;
    node.parent_id = parent_id;
    node.title = safe_title;
    node.body = body;
    node.description = description;
    node.tags = tags;
    node.sort_order = safe_sort_order;
    node.map_x = std::max(-1, map_x);
    node.map_y = std::max(-1, map_y);
    node.created_at = safe_created_at;
    node.updated_at = safe_updated_at;
    node.deleted_at.clear();
    return node;
}

bool PromptRepository::insertRevisionNoTransaction(const PromptNode &node, const QString &change_summary, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }
    if (node.id.isEmpty()) {
        setError(error_message, QStringLiteral("Cannot create a revision for an empty prompt id."));
        return false;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("INSERT INTO prompt_revisions "
                                 "(id, prompt_id, title, body, description, tags, created_at, change_summary) "
                                 "VALUES (:id, :prompt_id, :title, :body, :description, :tags, :created_at, :change_summary)"));
    query.bindValue(QStringLiteral(":id"), QUuid::createUuid().toString(QUuid::WithoutBraces));
    query.bindValue(QStringLiteral(":prompt_id"), node.id);
    query.bindValue(QStringLiteral(":title"), node.title);
    query.bindValue(QStringLiteral(":body"), node.body);
    query.bindValue(QStringLiteral(":description"), node.description);
    query.bindValue(QStringLiteral(":tags"), node.tags);
    query.bindValue(QStringLiteral(":created_at"), nowUtcIso());
    query.bindValue(QStringLiteral(":change_summary"), change_summary.trimmed().isEmpty()
                        ? QStringLiteral("Saved previous prompt state")
                        : change_summary.trimmed());

    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }
    return true;
}

bool PromptRepository::updateNodeNoRevision(const QString &id,
                                            const QString &title,
                                            const QString &body,
                                            const QString &description,
                                            const QString &tags,
                                            QString *error_message)
{
    const QString safe_title = title.trimmed().isEmpty() ? QStringLiteral("Untitled prompt") : title.trimmed();

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("UPDATE prompt_nodes "
                                 "SET title = :title, body = :body, description = :description, tags = :tags, updated_at = :updated_at "
                                 "WHERE id = :id AND deleted_at IS NULL"));
    query.bindValue(QStringLiteral(":id"), id);
    query.bindValue(QStringLiteral(":title"), safe_title);
    query.bindValue(QStringLiteral(":body"), body);
    query.bindValue(QStringLiteral(":description"), description);
    query.bindValue(QStringLiteral(":tags"), tags);
    query.bindValue(QStringLiteral(":updated_at"), nowUtcIso());

    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }

    if (query.numRowsAffected() == 0) {
        setError(error_message, QStringLiteral("Prompt node does not exist or is in Trash: %1").arg(id));
        return false;
    }

    return true;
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

    const auto current = loadNodeById(id, error_message);
    if (!current.has_value()) {
        return false;
    }
    if (!current->deleted_at.isEmpty()) {
        setError(error_message, QStringLiteral("Prompt node is in Trash and cannot be edited: %1").arg(id));
        return false;
    }

    const QString safe_title = title.trimmed().isEmpty() ? QStringLiteral("Untitled prompt") : title.trimmed();
    if (current->title == safe_title
        && current->body == body
        && current->description == description
        && current->tags == tags) {
        return true;
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    if (!insertRevisionNoTransaction(*current, QStringLiteral("Before edit"), error_message)
        || !updateNodeNoRevision(id, safe_title, body, description, tags, error_message)) {
        rollbackTransaction();
        return false;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return false;
    }

    return true;
}

bool PromptRepository::restoreRevision(const QString &revision_id, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    const auto revision = loadRevision(revision_id, error_message);
    if (!revision.has_value()) {
        return false;
    }

    const auto current = loadNodeById(revision->prompt_id, error_message);
    if (!current.has_value()) {
        return false;
    }
    if (!current->deleted_at.isEmpty()) {
        setError(error_message, QStringLiteral("Cannot restore a revision while the prompt is in Trash."));
        return false;
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    if (!insertRevisionNoTransaction(*current, QStringLiteral("Before restoring revision"), error_message)
        || !updateNodeNoRevision(revision->prompt_id,
                                 revision->title,
                                 revision->body,
                                 revision->description,
                                 revision->tags,
                                 error_message)) {
        rollbackTransaction();
        return false;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return false;
    }

    return true;
}

std::optional<PromptNode> PromptRepository::loadNodeById(const QString &id, QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return std::nullopt;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("SELECT %1 FROM prompt_nodes WHERE id = :id").arg(promptNodeSelectList()));
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return std::nullopt;
    }
    if (!query.next()) {
        setError(error_message, QStringLiteral("Prompt node does not exist: %1").arg(id));
        return std::nullopt;
    }
    return promptNodeFromQuery(query);
}

QVector<PromptNode> PromptRepository::loadChildrenOf(const QString &parent_id, QString *error_message) const
{
    QVector<PromptNode> children;
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return children;
    }

    QSqlQuery query(database_manager_.database());
    if (parent_id.isEmpty()) {
        query.prepare(QStringLiteral("SELECT %1 FROM prompt_nodes WHERE parent_id IS NULL AND deleted_at IS NULL ORDER BY sort_order, lower(title)")
                          .arg(promptNodeSelectList()));
    } else {
        query.prepare(QStringLiteral("SELECT %1 FROM prompt_nodes WHERE parent_id = :parent_id AND deleted_at IS NULL ORDER BY sort_order, lower(title)")
                          .arg(promptNodeSelectList()));
        query.bindValue(QStringLiteral(":parent_id"), parent_id);
    }

    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return children;
    }

    while (query.next()) {
        children.push_back(promptNodeFromQuery(query));
    }
    return children;
}

QStringList PromptRepository::subtreeIds(const QString &id, QString *error_message) const
{
    QStringList ids;
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return ids;
    }
    if (id.isEmpty()) {
        setError(error_message, QStringLiteral("Prompt id is empty."));
        return ids;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("WITH RECURSIVE subtree(id) AS ("
                                 "SELECT id FROM prompt_nodes WHERE id = :id "
                                 "UNION ALL "
                                 "SELECT p.id FROM prompt_nodes p JOIN subtree s ON p.parent_id = s.id"
                                 ") SELECT id FROM subtree"));
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return ids;
    }
    while (query.next()) {
        ids.push_back(query.value(0).toString());
    }
    if (ids.isEmpty()) {
        setError(error_message, QStringLiteral("Prompt node does not exist: %1").arg(id));
    }
    return ids;
}

std::optional<PromptNode> PromptRepository::copySubtreeRecursive(const QString &source_id,
                                                                 const QString &new_parent_id,
                                                                 const QString &root_title_override,
                                                                 QString *error_message)
{
    const auto source_node = loadNodeById(source_id, error_message);
    if (!source_node.has_value()) {
        return std::nullopt;
    }
    if (!source_node->deleted_at.isEmpty()) {
        setError(error_message, QStringLiteral("Trashed prompts cannot be copied."));
        return std::nullopt;
    }

    const QString copied_title = root_title_override.trimmed().isEmpty() ? source_node->title : root_title_override.trimmed();
    const auto copied_node = createNode(new_parent_id,
                                        copied_title,
                                        source_node->body,
                                        source_node->description,
                                        source_node->tags,
                                        error_message);
    if (!copied_node.has_value()) {
        return std::nullopt;
    }

    const QVector<PromptNode> children = loadChildrenOf(source_id, error_message);
    if (error_message != nullptr && !error_message->isEmpty()) {
        return std::nullopt;
    }

    for (const PromptNode &child : children) {
        if (!copySubtreeRecursive(child.id, copied_node->id, QString(), error_message).has_value()) {
            return std::nullopt;
        }
    }

    return copied_node;
}

std::optional<PromptNode> PromptRepository::copySubtree(const QString &source_id,
                                                        const QString &new_parent_id,
                                                        const QString &root_title_override,
                                                        QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return std::nullopt;
    }
    if (source_id.isEmpty()) {
        setError(error_message, QStringLiteral("Source prompt id is empty."));
        return std::nullopt;
    }
    if (source_id == new_parent_id) {
        setError(error_message, QStringLiteral("A prompt cannot be copied under itself."));
        return std::nullopt;
    }
    if (!new_parent_id.isEmpty()) {
        const auto parent = loadNodeById(new_parent_id, error_message);
        if (!parent.has_value()) {
            return std::nullopt;
        }
        if (!parent->deleted_at.isEmpty()) {
            setError(error_message, QStringLiteral("Cannot copy under a prompt that is in Trash."));
            return std::nullopt;
        }
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return std::nullopt;
    }

    QString copy_error;
    const auto copied_root = copySubtreeRecursive(source_id, new_parent_id, root_title_override, &copy_error);
    if (!copied_root.has_value()) {
        rollbackTransaction();
        setError(error_message, copy_error.isEmpty() ? QStringLiteral("Subtree copy failed.") : copy_error);
        return std::nullopt;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return std::nullopt;
    }

    return copied_root;
}

bool PromptRepository::updateNodeParent(const QString &id, const QString &parent_id, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }
    if (!parent_id.isEmpty()) {
        const auto parent = loadNodeById(parent_id, error_message);
        if (!parent.has_value()) {
            return false;
        }
        if (!parent->deleted_at.isEmpty()) {
            setError(error_message, QStringLiteral("Cannot move a prompt under a prompt that is in Trash."));
            return false;
        }
    }

    const int sort_order = nextSortOrder(parent_id, error_message);
    if (sort_order < 0) {
        return false;
    }

    QSqlQuery query(database_manager_.database());
    if (parent_id.isEmpty()) {
        query.prepare(QStringLiteral("UPDATE prompt_nodes "
                                     "SET parent_id = NULL, sort_order = :sort_order, updated_at = :updated_at "
                                     "WHERE id = :id AND deleted_at IS NULL"));
    } else {
        query.prepare(QStringLiteral("UPDATE prompt_nodes "
                                     "SET parent_id = :parent_id, sort_order = :sort_order, updated_at = :updated_at "
                                     "WHERE id = :id AND deleted_at IS NULL"));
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
        setError(error_message, QStringLiteral("Prompt node does not exist or is in Trash: %1").arg(id));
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
                                 "WHERE id = :id AND deleted_at IS NULL"));
    query.bindValue(QStringLiteral(":id"), id);
    query.bindValue(QStringLiteral(":map_x"), std::max(-1, map_x));
    query.bindValue(QStringLiteral(":map_y"), std::max(-1, map_y));
    query.bindValue(QStringLiteral(":updated_at"), nowUtcIso());

    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }

    if (query.numRowsAffected() == 0) {
        setError(error_message, QStringLiteral("Prompt node does not exist or is in Trash: %1").arg(id));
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

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("UPDATE prompt_nodes SET map_x = -1, map_y = -1, updated_at = :updated_at WHERE deleted_at IS NULL"));
    query.bindValue(QStringLiteral(":updated_at"), nowUtcIso());

    if (!query.exec()) {
        rollbackTransaction();
        setError(error_message, query.lastError().text());
        return false;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return false;
    }

    return true;
}

bool PromptRepository::trashNode(const QString &id, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    const QStringList ids = subtreeIds(id, error_message);
    if (ids.isEmpty()) {
        return false;
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("UPDATE prompt_nodes SET deleted_at = ?, updated_at = ? "
                                 "WHERE id IN (%1) AND deleted_at IS NULL")
                      .arg(sqlPlaceholders(ids.size())));
    const QString timestamp = nowUtcIso();
    query.addBindValue(timestamp);
    query.addBindValue(timestamp);
    for (const QString &node_id : ids) {
        query.addBindValue(node_id);
    }

    if (!query.exec()) {
        rollbackTransaction();
        setError(error_message, query.lastError().text());
        return false;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return false;
    }
    return true;
}

bool PromptRepository::restoreNode(const QString &id, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    const auto node = loadNodeById(id, error_message);
    if (!node.has_value()) {
        return false;
    }
    const QStringList ids = subtreeIds(id, error_message);
    if (ids.isEmpty()) {
        return false;
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    QString root_parent_id = node->parent_id;
    if (!root_parent_id.isEmpty()) {
        QString parent_error;
        const auto parent = loadNodeById(root_parent_id, &parent_error);
        if (!parent.has_value() || !parent->deleted_at.isEmpty()) {
            // Restore safely as a root if the original parent is still in Trash or missing.
            root_parent_id.clear();
        }
    }

    if (root_parent_id != node->parent_id) {
        const int restored_sort_order = nextSortOrder(QString(), error_message);
        if (restored_sort_order < 0) {
            rollbackTransaction();
            return false;
        }
        QSqlQuery parent_query(database_manager_.database());
        parent_query.prepare(QStringLiteral("UPDATE prompt_nodes SET parent_id = NULL, sort_order = :sort_order, updated_at = :updated_at WHERE id = :id"));
        parent_query.bindValue(QStringLiteral(":id"), id);
        parent_query.bindValue(QStringLiteral(":sort_order"), restored_sort_order);
        parent_query.bindValue(QStringLiteral(":updated_at"), nowUtcIso());
        if (!parent_query.exec()) {
            rollbackTransaction();
            setError(error_message, parent_query.lastError().text());
            return false;
        }
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("UPDATE prompt_nodes SET deleted_at = NULL, updated_at = ? WHERE id IN (%1)")
                      .arg(sqlPlaceholders(ids.size())));
    query.addBindValue(nowUtcIso());
    for (const QString &node_id : ids) {
        query.addBindValue(node_id);
    }
    if (!query.exec()) {
        rollbackTransaction();
        setError(error_message, query.lastError().text());
        return false;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return false;
    }
    return true;
}

bool PromptRepository::permanentlyRemoveNode(const QString &id, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    const QStringList ids = subtreeIds(id, error_message);
    if (ids.isEmpty()) {
        return false;
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("DELETE FROM prompt_nodes WHERE id IN (%1)")
                      .arg(sqlPlaceholders(ids.size())));
    for (const QString &node_id : ids) {
        query.addBindValue(node_id);
    }

    if (!query.exec()) {
        rollbackTransaction();
        setError(error_message, query.lastError().text());
        return false;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return false;
    }

    return true;
}

bool PromptRepository::removeNode(const QString &id, QString *error_message)
{
    return trashNode(id, error_message);
}

bool PromptRepository::clearAllNodes(QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    QSqlQuery query(database_manager_.database());
    if (!query.exec(QStringLiteral("DELETE FROM prompt_nodes"))) {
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
        query.prepare(QStringLiteral("SELECT COALESCE(MAX(sort_order), -1) + 1 FROM prompt_nodes WHERE parent_id IS NULL AND deleted_at IS NULL"));
    } else {
        query.prepare(QStringLiteral("SELECT COALESCE(MAX(sort_order), -1) + 1 FROM prompt_nodes WHERE parent_id = :parent_id AND deleted_at IS NULL"));
        query.bindValue(QStringLiteral(":parent_id"), parent_id);
    }

    if (!query.exec() || !query.next()) {
        setError(error_message, query.lastError().text());
        return -1;
    }

    return query.value(0).toInt();
}
