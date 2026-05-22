#include "prompt/promptrepository.h"

#include "prompt/promptdatabasemigrator.h"

#include <QDateTime>
#include <QDate>
#include <QTimeZone>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSet>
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
    return QStringLiteral("id, parent_id, title, body, description, tags, sort_order, map_x, map_y, created_at, updated_at, deleted_at, is_locked");
}

QString linkedPromptNodeSelectList()
{
    return QStringLiteral("p.id, p.parent_id, p.title, p.body, p.description, p.tags, "
                          "p.sort_order, p.map_x, p.map_y, p.created_at, p.updated_at, p.deleted_at, p.is_locked, "
                          "pl.target_prompt_id, t.title, t.body, t.description, t.tags, t.deleted_at, "
                          "CASE WHEN pl.target_prompt_id IS NOT NULL AND t.id IS NULL THEN 1 ELSE 0 END");
}

QString linkedPromptNodeJoinSql()
{
    return QStringLiteral("LEFT JOIN prompt_links pl ON pl.alias_prompt_id = p.id "
                          "LEFT JOIN prompt_nodes t ON t.id = pl.target_prompt_id");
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
    node.is_locked = query.value(12).toInt() != 0;
    return node;
}

PromptNode linkedPromptNodeFromQuery(const QSqlQuery &query)
{
    PromptNode node = promptNodeFromQuery(query);
    node.link_target_id = query.value(13).toString();
    node.link_target_title = query.value(14).toString();
    node.link_target_body = query.value(15).toString();
    node.link_target_description = query.value(16).toString();
    node.link_target_tags = query.value(17).toString();
    node.link_target_deleted = !query.value(18).isNull() && !query.value(18).toString().isEmpty();
    node.link_target_missing = query.value(19).toInt() != 0;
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


QString savepointName(int depth)
{
    return QStringLiteral("promout_repository_sp_%1").arg(depth);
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

QString normalizeTagName(QString tag)
{
    tag = tag.trimmed();
    while (tag.startsWith(QLatin1Char('#'))) {
        tag.remove(0, 1);
        tag = tag.trimmed();
    }
    return tag.simplified();
}

QString normalizedTagKey(const QString &tag)
{
    return normalizeTagName(tag).toCaseFolded();
}

QStringList normalizedTagNamesFromCsv(const QString &tags)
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

QString nonNullSqlText(QString value)
{
    if (value.isNull()) {
        return QStringLiteral("");
    }
    return value;
}

QString normalizedTagCsv(const QString &tags)
{
    return nonNullSqlText(normalizedTagNamesFromCsv(tags).join(QLatin1Char(',')));
}

QString tagCsvForStorage(const QStringList &tag_names)
{
    return nonNullSqlText(tag_names.join(QLatin1Char(',')));
}

QStringList sortedUniqueIds(QStringList ids)
{
    ids.removeAll(QString());
    ids.removeDuplicates();
    std::sort(ids.begin(), ids.end());
    return ids;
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

QStringList normalizedSearchTokens(const QString &search_text)
{
    QStringList tokens;
    QString current;
    const QString folded = search_text.toCaseFolded();
    for (const QChar character : folded) {
        if (character.isLetterOrNumber() || character == QLatin1Char('_')) {
            current.append(character);
        } else {
            if (!current.isEmpty()) {
                tokens.push_back(current);
                current.clear();
            }
        }
    }
    if (!current.isEmpty()) {
        tokens.push_back(current);
    }
    tokens.removeDuplicates();
    return tokens;
}

QString searchableTextForNode(const PromptNode &node)
{
    QStringList parts;
    parts.reserve(8);
    parts << node.title << node.effectiveBody() << node.effectiveDescription() << node.effectiveTags()
          << node.link_target_title << node.link_target_id;

    const QStringList tag_pieces = node.effectiveTags().split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &tag_piece : tag_pieces) {
        const QString tag = tag_piece.trimmed();
        if (!tag.isEmpty()) {
            parts << tag;
            parts << QStringLiteral("#%1").arg(tag.startsWith(QLatin1Char('#')) ? tag.mid(1) : tag);
        }
    }

    return parts.join(QLatin1Char(' ')).toCaseFolded();
}

QString fts5QueryFromTokens(const QStringList &tokens)
{
    QStringList terms;
    terms.reserve(tokens.size());
    for (const QString &token : tokens) {
        if (token.isEmpty()) {
            continue;
        }
        QString escaped = token;
        escaped.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        terms.push_back(QStringLiteral("\"%1\"").arg(escaped));
    }
    return terms.join(QStringLiteral(" AND "));
}

bool insertSeedUsageEvent(const QSqlDatabase &database,
                          const QString &prompt_id,
                          const QString &action,
                          int text_chars,
                          int estimated_tokens,
                          const QString &created_at,
                          QString *error_message)
{
    QSqlQuery event_query(database);
    event_query.prepare(QStringLiteral("INSERT INTO prompt_usage_events(prompt_id, action, text_chars, estimated_tokens, created_at) "
                                       "VALUES(:prompt_id, :action, :text_chars, :estimated_tokens, :created_at)"));
    event_query.bindValue(QStringLiteral(":prompt_id"), prompt_id);
    event_query.bindValue(QStringLiteral(":action"), action);
    event_query.bindValue(QStringLiteral(":text_chars"), text_chars);
    event_query.bindValue(QStringLiteral(":estimated_tokens"), estimated_tokens);
    event_query.bindValue(QStringLiteral(":created_at"), created_at);
    if (!event_query.exec()) {
        setError(error_message, event_query.lastError().text());
        return false;
    }

    QSqlQuery daily_query(database);
    daily_query.prepare(QStringLiteral("INSERT INTO prompt_usage_daily(event_date, prompt_id, action, uses, text_chars, estimated_tokens) "
                                       "VALUES(:event_date, :prompt_id, :action, 1, :text_chars, :estimated_tokens) "
                                       "ON CONFLICT(event_date, prompt_id, action) DO UPDATE SET "
                                       "uses = uses + 1, "
                                       "text_chars = text_chars + excluded.text_chars, "
                                       "estimated_tokens = estimated_tokens + excluded.estimated_tokens"));
    daily_query.bindValue(QStringLiteral(":event_date"), created_at.left(10));
    daily_query.bindValue(QStringLiteral(":prompt_id"), prompt_id);
    daily_query.bindValue(QStringLiteral(":action"), action);
    daily_query.bindValue(QStringLiteral(":text_chars"), text_chars);
    daily_query.bindValue(QStringLiteral(":estimated_tokens"), estimated_tokens);
    if (!daily_query.exec()) {
        setError(error_message, daily_query.lastError().text());
        return false;
    }

    QSqlQuery totals_query(database);
    totals_query.prepare(QStringLiteral("UPDATE prompt_usage_totals "
                                        "SET uses = uses + 1, "
                                        "text_chars = text_chars + :text_chars, "
                                        "estimated_tokens = estimated_tokens + :estimated_tokens "
                                        "WHERE singleton_id = 1"));
    totals_query.bindValue(QStringLiteral(":text_chars"), text_chars);
    totals_query.bindValue(QStringLiteral(":estimated_tokens"), estimated_tokens);
    if (!totals_query.exec()) {
        setError(error_message, totals_query.lastError().text());
        return false;
    }

    return true;
}
} // namespace

bool PromptRepository::open(const QString &database_path, QString *error_message)
{
    const QString path = database_path.isEmpty() ? defaultDatabasePath() : database_path;
    fts5_available_cache_.reset();
    return database_manager_.open(path, error_message);
}

void PromptRepository::close()
{
    transaction_depth_ = 0;
    fts5_available_cache_.reset();
    database_manager_.close();
}

bool PromptRepository::initializeSchema(QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    fts5_available_cache_.reset();
    const bool ok = PromptDatabaseMigrator::migrate(database_manager_.database(), databasePath(), nullptr, error_message);
    fts5_available_cache_.reset();
    return ok;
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

    QSqlQuery totals_init_query(database_manager_.database());
    if (!totals_init_query.exec(QStringLiteral("INSERT INTO prompt_usage_totals(singleton_id, uses, text_chars, estimated_tokens) "
                                               "VALUES(1, 0, 0, 0) "
                                               "ON CONFLICT(singleton_id) DO NOTHING"))) {
        rollbackTransaction();
        setError(error_message, totals_init_query.lastError().text());
        return false;
    }

    const QVector<QString> prompt_ids{
        general->id,
        coding->id,
        debugging->id,
        research->id
    };
    const QVector<QString> actions{
        QStringLiteral("copy"),
        QStringLiteral("copy_chain"),
        QStringLiteral("copy_markdown"),
        QStringLiteral("copy_custom")
    };

    const QDate today = QDate::currentDate();
    // Seed a long synthetic history for first-launch visualization/testing:
    // up to ~3 years with varying density so charts show diverse patterns.
    for (int day_offset = 0; day_offset < 1080; ++day_offset) {
        const QDate date = today.addDays(-day_offset);
        const int month_bucket = day_offset / 30;
        const int era = std::max(0, 10 - (month_bucket / 4));
        const int weekly_wave = ((day_offset % 14) < 7) ? 2 : 0;
        const int monthly_wave = ((day_offset % 31) == 0) ? 3 : 0;
        const int burst = ((day_offset % 53) == 0) ? 5 : 0;
        const int daily_volume = std::max(0, era + weekly_wave + monthly_wave + burst - 2);
        if (daily_volume <= 0) {
            continue;
        }

        for (int i = 0; i < daily_volume; ++i) {
            const int prompt_index = (day_offset + (i * 3)) % prompt_ids.size();
            const int action_index = (day_offset + i) % actions.size();
            const int chars = 180 + ((day_offset * 13 + i * 41) % 820);
            const int tokens = std::max(1, (chars + 3) / 4);
            const int hour = 8 + ((day_offset + i) % 12);
            const int minute = (day_offset * 7 + i * 11) % 60;
            const int second = (day_offset * 5 + i * 17) % 60;
            const QString created_at = QDateTime(date,
                                                 QTime(hour, minute, second),
                                                 QTimeZone::UTC).toString(Qt::ISODateWithMs);
            if (!insertSeedUsageEvent(database_manager_.database(),
                                      prompt_ids[prompt_index],
                                      actions[action_index],
                                      chars,
                                      tokens,
                                      created_at,
                                      error_message)) {
                rollbackTransaction();
                return false;
            }
        }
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

    if (transaction_depth_ == 0) {
        if (!database_manager_.database().transaction()) {
            setError(error_message, database_manager_.database().lastError().text());
            return false;
        }
    } else {
        if (!executeSql(database_manager_.database(), QStringLiteral("SAVEPOINT %1").arg(savepointName(transaction_depth_)), error_message)) {
            return false;
        }
    }

    ++transaction_depth_;
    return true;
}

bool PromptRepository::commitTransaction(QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }
    if (transaction_depth_ <= 0) {
        setError(error_message, QStringLiteral("No repository transaction is active."));
        return false;
    }

    if (transaction_depth_ == 1) {
        if (!database_manager_.database().commit()) {
            setError(error_message, database_manager_.database().lastError().text());
            return false;
        }
        transaction_depth_ = 0;
        return true;
    }

    const int savepoint_depth = transaction_depth_ - 1;
    if (!executeSql(database_manager_.database(), QStringLiteral("RELEASE SAVEPOINT %1").arg(savepointName(savepoint_depth)), error_message)) {
        return false;
    }
    --transaction_depth_;
    return true;
}

void PromptRepository::rollbackTransaction()
{
    if (!database_manager_.isOpen() || transaction_depth_ <= 0) {
        return;
    }

    if (transaction_depth_ == 1) {
        database_manager_.database().rollback();
        transaction_depth_ = 0;
        return;
    }

    const int savepoint_depth = transaction_depth_ - 1;
    QSqlQuery rollback_query(database_manager_.database());
    rollback_query.exec(QStringLiteral("ROLLBACK TO SAVEPOINT %1").arg(savepointName(savepoint_depth)));
    QSqlQuery release_query(database_manager_.database());
    release_query.exec(QStringLiteral("RELEASE SAVEPOINT %1").arg(savepointName(savepoint_depth)));
    --transaction_depth_;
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
    const QString sql = QStringLiteral("SELECT %1 FROM prompt_nodes p %2 "
                                       "WHERE p.deleted_at IS NULL "
                                       "ORDER BY COALESCE(p.parent_id, ''), p.sort_order, lower(p.title)")
                            .arg(linkedPromptNodeSelectList(), linkedPromptNodeJoinSql());
    if (!query.exec(sql)) {
        setError(error_message, query.lastError().text());
        return nodes;
    }

    while (query.next()) {
        nodes.push_back(linkedPromptNodeFromQuery(query));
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
    const QString sql = QStringLiteral("SELECT %1 FROM prompt_nodes p %2 "
                                       "WHERE p.deleted_at IS NOT NULL "
                                       "ORDER BY p.deleted_at DESC, COALESCE(p.parent_id, ''), p.sort_order, lower(p.title)")
                            .arg(linkedPromptNodeSelectList(), linkedPromptNodeJoinSql());
    if (!query.exec(sql)) {
        setError(error_message, query.lastError().text());
        return nodes;
    }

    while (query.next()) {
        nodes.push_back(linkedPromptNodeFromQuery(query));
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

bool PromptRepository::isFullTextSearchAvailable(QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    if (fts5_available_cache_.has_value()) {
        return *fts5_available_cache_;
    }

    QString table_error;
    const bool has_table = tableExists(database_manager_.database(), QStringLiteral("prompt_nodes_fts"), &table_error);
    if (!table_error.isEmpty()) {
        setError(error_message, table_error);
        fts5_available_cache_ = false;
        return false;
    }
    if (!has_table) {
        fts5_available_cache_ = false;
        return false;
    }

    const bool available = sqliteFts5Available(database_manager_.database());
    fts5_available_cache_ = available;
    return available;
}

QStringList PromptRepository::searchPromptIds(const QString &search_text, QString *error_message) const
{
    return searchPromptIds(search_text, SearchBackend::Auto, error_message);
}

QStringList PromptRepository::searchPromptIds(const QString &search_text, SearchBackend backend, QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return {};
    }

    const QStringList tokens = normalizedSearchTokens(search_text);
    if (tokens.isEmpty()) {
        return {};
    }

    constexpr bool include_trashed = false;
    if (backend == SearchBackend::Fallback) {
        return searchPromptIdsWithFallback(tokens, include_trashed, error_message);
    }

    QString availability_error;
    const bool fts_available = isFullTextSearchAvailable(&availability_error);
    if (backend == SearchBackend::Fts5 && !fts_available) {
        setError(error_message,
                 availability_error.isEmpty()
                     ? QStringLiteral("SQLite FTS5 search index is not available for this database.")
                     : availability_error);
        return {};
    }

    if (fts_available) {
        QString fts_error;
        const QStringList fts_ids = searchPromptIdsWithFts5(tokens, include_trashed, &fts_error);
        if (fts_error.isEmpty()) {
            return fts_ids;
        }
        if (backend == SearchBackend::Fts5) {
            setError(error_message, fts_error);
            return {};
        }
    }

    // Auto mode falls back to deterministic in-memory filtering if FTS5 is not compiled
    // into SQLite, the virtual table is missing, or MATCH fails for any reason.
    return searchPromptIdsWithFallback(tokens, include_trashed, error_message);
}

bool PromptRepository::rebuildFullTextSearchIndex(QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }
    if (!isFullTextSearchAvailable(error_message)) {
        return false;
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    QSqlQuery clear_query(database_manager_.database());
    if (!clear_query.exec(QStringLiteral("DELETE FROM prompt_nodes_fts"))) {
        rollbackTransaction();
        setError(error_message, clear_query.lastError().text());
        return false;
    }

    QSqlQuery rebuild_query(database_manager_.database());
    if (!rebuild_query.exec(QStringLiteral("INSERT INTO prompt_nodes_fts(prompt_id, title, body, description, tags) "
                                           "SELECT id, title, body, description, tags FROM prompt_nodes WHERE deleted_at IS NULL"))) {
        rollbackTransaction();
        setError(error_message, rebuild_query.lastError().text());
        return false;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return false;
    }
    return true;
}


QStringList PromptRepository::loadTagNames(QString *error_message) const
{
    QStringList tags;
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return tags;
    }

    QString table_error;
    if (!tableExists(database_manager_.database(), QStringLiteral("tags"), &table_error)) {
        if (!table_error.isEmpty()) {
            setError(error_message, table_error);
        }
        return tags;
    }

    QSqlQuery query(database_manager_.database());
    query.setForwardOnly(true);
    query.prepare(QStringLiteral("SELECT t.name "
                                 "FROM tags t "
                                 "WHERE EXISTS (SELECT 1 FROM prompt_tags pt JOIN prompt_nodes p ON p.id = pt.prompt_id "
                                 "              WHERE pt.tag_id = t.id AND p.deleted_at IS NULL) "
                                 "ORDER BY lower(t.name), t.name"));
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return tags;
    }
    while (query.next()) {
        tags.push_back(query.value(0).toString());
    }
    return tags;
}

QStringList PromptRepository::promptIdsForTag(const QString &tag_name, QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return {};
    }

    const QString key = normalizedTagKey(tag_name);
    if (key.isEmpty()) {
        return {};
    }

    QSqlQuery query(database_manager_.database());
    query.setForwardOnly(true);
    query.prepare(QStringLiteral("SELECT p.id "
                                 "FROM prompt_nodes p "
                                 "JOIN prompt_tags pt ON pt.prompt_id = p.id "
                                 "JOIN tags t ON t.id = pt.tag_id "
                                 "WHERE t.normalized_name = :normalized_name AND p.deleted_at IS NULL "
                                 "ORDER BY lower(p.title), p.updated_at DESC, p.id"));
    query.bindValue(QStringLiteral(":normalized_name"), key);
    QStringList ids;
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return ids;
    }
    while (query.next()) {
        ids.push_back(query.value(0).toString());
    }
    return ids;
}

bool PromptRepository::renameTag(const QString &old_name, const QString &new_name, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    const QString old_key = normalizedTagKey(old_name);
    const QString normalized_new_name = normalizeTagName(new_name);
    const QString new_key = normalized_new_name.toCaseFolded();
    if (old_key.isEmpty() || new_key.isEmpty()) {
        setError(error_message, QStringLiteral("Tag names cannot be empty."));
        return false;
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    QSqlQuery source_query(database_manager_.database());
    source_query.prepare(QStringLiteral("SELECT id FROM tags WHERE normalized_name = :normalized_name"));
    source_query.bindValue(QStringLiteral(":normalized_name"), old_key);
    if (!source_query.exec()) {
        rollbackTransaction();
        setError(error_message, source_query.lastError().text());
        return false;
    }
    if (!source_query.next()) {
        rollbackTransaction();
        setError(error_message, QStringLiteral("Tag does not exist: %1").arg(normalizeTagName(old_name)));
        return false;
    }
    const QString source_id = source_query.value(0).toString();

    if (old_key != new_key) {
        QSqlQuery target_query(database_manager_.database());
        target_query.prepare(QStringLiteral("SELECT id FROM tags WHERE normalized_name = :normalized_name"));
        target_query.bindValue(QStringLiteral(":normalized_name"), new_key);
        if (!target_query.exec()) {
            rollbackTransaction();
            setError(error_message, target_query.lastError().text());
            return false;
        }
        if (target_query.next()) {
            rollbackTransaction();
            setError(error_message, QStringLiteral("Target tag already exists. Use merge instead: %1").arg(normalized_new_name));
            return false;
        }
    }

    const QStringList affected_ids = promptIdsForTagIdNoTransaction(source_id, true, error_message);
    if (error_message != nullptr && !error_message->isEmpty()) {
        rollbackTransaction();
        return false;
    }

    QSqlQuery update_query(database_manager_.database());
    update_query.prepare(QStringLiteral("UPDATE tags SET name = :name, normalized_name = :normalized_name, updated_at = :updated_at WHERE id = :id"));
    update_query.bindValue(QStringLiteral(":id"), source_id);
    update_query.bindValue(QStringLiteral(":name"), normalized_new_name);
    update_query.bindValue(QStringLiteral(":normalized_name"), new_key);
    update_query.bindValue(QStringLiteral(":updated_at"), nowUtcIso());
    if (!update_query.exec()) {
        rollbackTransaction();
        setError(error_message, update_query.lastError().text());
        return false;
    }

    const QString timestamp = nowUtcIso();
    if (!refreshTagCacheForPromptsNoTransaction(affected_ids, timestamp, true, error_message)) {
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

bool PromptRepository::mergeTags(const QString &source_name, const QString &target_name, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    const QString source_key = normalizedTagKey(source_name);
    const QString normalized_target_name = normalizeTagName(target_name);
    const QString target_key = normalized_target_name.toCaseFolded();
    if (source_key.isEmpty() || target_key.isEmpty()) {
        setError(error_message, QStringLiteral("Tag names cannot be empty."));
        return false;
    }
    if (source_key == target_key) {
        return renameTag(source_name, normalized_target_name, error_message);
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    QSqlQuery source_query(database_manager_.database());
    source_query.prepare(QStringLiteral("SELECT id FROM tags WHERE normalized_name = :normalized_name"));
    source_query.bindValue(QStringLiteral(":normalized_name"), source_key);
    if (!source_query.exec()) {
        rollbackTransaction();
        setError(error_message, source_query.lastError().text());
        return false;
    }
    if (!source_query.next()) {
        rollbackTransaction();
        setError(error_message, QStringLiteral("Source tag does not exist: %1").arg(normalizeTagName(source_name)));
        return false;
    }
    const QString source_id = source_query.value(0).toString();

    QSqlQuery target_query(database_manager_.database());
    target_query.prepare(QStringLiteral("SELECT id FROM tags WHERE normalized_name = :normalized_name"));
    target_query.bindValue(QStringLiteral(":normalized_name"), target_key);
    if (!target_query.exec()) {
        rollbackTransaction();
        setError(error_message, target_query.lastError().text());
        return false;
    }

    if (!target_query.next()) {
        rollbackTransaction();
        return renameTag(source_name, normalized_target_name, error_message);
    }
    const QString target_id = target_query.value(0).toString();

    const QStringList affected_ids = promptIdsForTagIdNoTransaction(source_id, true, error_message);
    if (error_message != nullptr && !error_message->isEmpty()) {
        rollbackTransaction();
        return false;
    }

    QSqlQuery insert_query(database_manager_.database());
    insert_query.prepare(QStringLiteral("INSERT OR IGNORE INTO prompt_tags(prompt_id, tag_id) "
                                        "SELECT prompt_id, :target_id FROM prompt_tags WHERE tag_id = :source_id"));
    insert_query.bindValue(QStringLiteral(":target_id"), target_id);
    insert_query.bindValue(QStringLiteral(":source_id"), source_id);
    if (!insert_query.exec()) {
        rollbackTransaction();
        setError(error_message, insert_query.lastError().text());
        return false;
    }

    QSqlQuery delete_links_query(database_manager_.database());
    delete_links_query.prepare(QStringLiteral("DELETE FROM prompt_tags WHERE tag_id = :source_id"));
    delete_links_query.bindValue(QStringLiteral(":source_id"), source_id);
    if (!delete_links_query.exec()) {
        rollbackTransaction();
        setError(error_message, delete_links_query.lastError().text());
        return false;
    }

    QSqlQuery delete_tag_query(database_manager_.database());
    delete_tag_query.prepare(QStringLiteral("DELETE FROM tags WHERE id = :source_id"));
    delete_tag_query.bindValue(QStringLiteral(":source_id"), source_id);
    if (!delete_tag_query.exec()) {
        rollbackTransaction();
        setError(error_message, delete_tag_query.lastError().text());
        return false;
    }

    const QString timestamp = nowUtcIso();
    if (!refreshTagCacheForPromptsNoTransaction(affected_ids, timestamp, true, error_message)) {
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

bool PromptRepository::deleteTag(const QString &tag_name, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    const QString key = normalizedTagKey(tag_name);
    if (key.isEmpty()) {
        setError(error_message, QStringLiteral("Tag name cannot be empty."));
        return false;
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    QSqlQuery tag_query(database_manager_.database());
    tag_query.prepare(QStringLiteral("SELECT id FROM tags WHERE normalized_name = :normalized_name"));
    tag_query.bindValue(QStringLiteral(":normalized_name"), key);
    if (!tag_query.exec()) {
        rollbackTransaction();
        setError(error_message, tag_query.lastError().text());
        return false;
    }
    if (!tag_query.next()) {
        rollbackTransaction();
        setError(error_message, QStringLiteral("Tag does not exist: %1").arg(normalizeTagName(tag_name)));
        return false;
    }
    const QString tag_id = tag_query.value(0).toString();
    const QStringList affected_ids = promptIdsForTagIdNoTransaction(tag_id, true, error_message);
    if (error_message != nullptr && !error_message->isEmpty()) {
        rollbackTransaction();
        return false;
    }

    QSqlQuery delete_links_query(database_manager_.database());
    delete_links_query.prepare(QStringLiteral("DELETE FROM prompt_tags WHERE tag_id = :tag_id"));
    delete_links_query.bindValue(QStringLiteral(":tag_id"), tag_id);
    if (!delete_links_query.exec()) {
        rollbackTransaction();
        setError(error_message, delete_links_query.lastError().text());
        return false;
    }

    QSqlQuery delete_tag_query(database_manager_.database());
    delete_tag_query.prepare(QStringLiteral("DELETE FROM tags WHERE id = :tag_id"));
    delete_tag_query.bindValue(QStringLiteral(":tag_id"), tag_id);
    if (!delete_tag_query.exec()) {
        rollbackTransaction();
        setError(error_message, delete_tag_query.lastError().text());
        return false;
    }

    const QString timestamp = nowUtcIso();
    if (!refreshTagCacheForPromptsNoTransaction(affected_ids, timestamp, true, error_message)) {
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
    const QString safe_title = title.trimmed().isEmpty() ? QStringLiteral("Untitled prompt") : title.trimmed();
    const QString safe_body = nonNullSqlText(body);
    const QString safe_description = nonNullSqlText(description);
    const QString normalized_tags = normalizedTagCsv(tags);
    const int sort_order = nextSortOrder(parent_id, error_message);
    if (sort_order < 0) {
        return std::nullopt;
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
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
    query.bindValue(QStringLiteral(":title"), safe_title);
    query.bindValue(QStringLiteral(":body"), safe_body);
    query.bindValue(QStringLiteral(":description"), safe_description);
    query.bindValue(QStringLiteral(":tags"), normalized_tags);
    query.bindValue(QStringLiteral(":sort_order"), sort_order);
    query.bindValue(QStringLiteral(":created_at"), timestamp);
    query.bindValue(QStringLiteral(":updated_at"), timestamp);

    if (!query.exec()) {
        rollbackTransaction();
        setError(error_message, query.lastError().text());
        return std::nullopt;
    }

    if (!setPromptTagsNoTransaction(id, tags, timestamp, false, error_message)) {
        rollbackTransaction();
        return std::nullopt;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return std::nullopt;
    }

    PromptNode node;
    node.id = id;
    node.parent_id = parent_id;
    node.title = safe_title;
    node.body = safe_body;
    node.description = safe_description;
    node.tags = normalized_tags;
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
    const QString safe_body = nonNullSqlText(body);
    const QString safe_description = nonNullSqlText(description);
    const QString safe_created_at = created_at.trimmed().isEmpty() ? nowUtcIso() : created_at.trimmed();
    const QString safe_updated_at = updated_at.trimmed().isEmpty() ? safe_created_at : updated_at.trimmed();
    const QString normalized_tags = normalizedTagCsv(tags);
    const int safe_sort_order = sort_order < 0 ? nextSortOrder(parent_id, error_message) : sort_order;
    if (safe_sort_order < 0) {
        return std::nullopt;
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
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
    query.bindValue(QStringLiteral(":body"), safe_body);
    query.bindValue(QStringLiteral(":description"), safe_description);
    query.bindValue(QStringLiteral(":tags"), normalized_tags);
    query.bindValue(QStringLiteral(":sort_order"), safe_sort_order);
    query.bindValue(QStringLiteral(":map_x"), std::max(-1, map_x));
    query.bindValue(QStringLiteral(":map_y"), std::max(-1, map_y));
    query.bindValue(QStringLiteral(":created_at"), safe_created_at);
    query.bindValue(QStringLiteral(":updated_at"), safe_updated_at);

    if (!query.exec()) {
        rollbackTransaction();
        setError(error_message, query.lastError().text());
        return std::nullopt;
    }

    if (!setPromptTagsNoTransaction(node_id, tags, safe_updated_at, false, error_message)) {
        rollbackTransaction();
        return std::nullopt;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return std::nullopt;
    }

    PromptNode node;
    node.id = node_id;
    node.parent_id = parent_id;
    node.title = safe_title;
    node.body = safe_body;
    node.description = safe_description;
    node.tags = normalized_tags;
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
    query.bindValue(QStringLiteral(":title"), node.title.trimmed().isEmpty() ? QStringLiteral("Untitled prompt") : node.title.trimmed());
    query.bindValue(QStringLiteral(":body"), nonNullSqlText(node.body));
    query.bindValue(QStringLiteral(":description"), nonNullSqlText(node.description));
    query.bindValue(QStringLiteral(":tags"), normalizedTagCsv(node.tags));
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
    const QString safe_body = nonNullSqlText(body);
    const QString safe_description = nonNullSqlText(description);
    const QString timestamp = nowUtcIso();

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("UPDATE prompt_nodes "
                                 "SET title = :title, body = :body, description = :description, updated_at = :updated_at "
                                 "WHERE id = :id AND deleted_at IS NULL"));
    query.bindValue(QStringLiteral(":id"), id);
    query.bindValue(QStringLiteral(":title"), safe_title);
    query.bindValue(QStringLiteral(":body"), safe_body);
    query.bindValue(QStringLiteral(":description"), safe_description);
    query.bindValue(QStringLiteral(":updated_at"), timestamp);

    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }

    if (query.numRowsAffected() == 0) {
        setError(error_message, QStringLiteral("Prompt node does not exist or is in Trash: %1").arg(id));
        return false;
    }

    return setPromptTagsNoTransaction(id, tags, timestamp, false, error_message);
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
    const QString safe_body = nonNullSqlText(body);
    const QString safe_description = nonNullSqlText(description);
    const QString normalized_tags = normalizedTagCsv(tags);
    if (current->title == safe_title
        && current->body == safe_body
        && current->description == safe_description
        && current->tags == normalized_tags) {
        return true;
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    if (!insertRevisionNoTransaction(*current, QStringLiteral("Before edit"), error_message)
        || !updateNodeNoRevision(id, safe_title, safe_body, safe_description, tags, error_message)) {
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
    query.prepare(QStringLiteral("SELECT %1 FROM prompt_nodes p %2 WHERE p.id = :id")
                      .arg(linkedPromptNodeSelectList(), linkedPromptNodeJoinSql()));
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return std::nullopt;
    }
    if (!query.next()) {
        setError(error_message, QStringLiteral("Prompt node does not exist: %1").arg(id));
        return std::nullopt;
    }
    return linkedPromptNodeFromQuery(query);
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
        query.prepare(QStringLiteral("SELECT %1 FROM prompt_nodes p %2 "
                                     "WHERE p.parent_id IS NULL AND p.deleted_at IS NULL "
                                     "ORDER BY p.sort_order, lower(p.title)")
                          .arg(linkedPromptNodeSelectList(), linkedPromptNodeJoinSql()));
    } else {
        query.prepare(QStringLiteral("SELECT %1 FROM prompt_nodes p %2 "
                                     "WHERE p.parent_id = :parent_id AND p.deleted_at IS NULL "
                                     "ORDER BY p.sort_order, lower(p.title)")
                          .arg(linkedPromptNodeSelectList(), linkedPromptNodeJoinSql()));
        query.bindValue(QStringLiteral(":parent_id"), parent_id);
    }

    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return children;
    }

    while (query.next()) {
        children.push_back(linkedPromptNodeFromQuery(query));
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
    if (source_node->hasBrokenLink()) {
        setError(error_message, QStringLiteral("Broken prompt references cannot be copied until they are restored or unlinked."));
        return std::nullopt;
    }

    const QString copied_title = root_title_override.trimmed().isEmpty() ? source_node->title : root_title_override.trimmed();
    const auto copied_node = createNode(new_parent_id,
                                        copied_title,
                                        source_node->effectiveBody(),
                                        source_node->effectiveDescription(),
                                        source_node->effectiveTags(),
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


std::optional<PromptRepository::PromptLink> PromptRepository::loadLinkForAlias(const QString &alias_id, QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return std::nullopt;
    }
    const QString safe_alias_id = alias_id.trimmed();
    if (safe_alias_id.isEmpty()) {
        return std::nullopt;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("SELECT alias_prompt_id, target_prompt_id, created_at, updated_at "
                                 "FROM prompt_links WHERE alias_prompt_id = :alias_prompt_id"));
    query.bindValue(QStringLiteral(":alias_prompt_id"), safe_alias_id);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return std::nullopt;
    }
    if (!query.next()) {
        return std::nullopt;
    }

    PromptLink link;
    link.alias_prompt_id = query.value(0).toString();
    link.target_prompt_id = query.value(1).toString();
    link.created_at = query.value(2).toString();
    link.updated_at = query.value(3).toString();
    return link;
}

QString PromptRepository::resolveLinkTargetId(const QString &id, QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return QString();
    }
    return resolveLinkTargetIdNoTransaction(id, error_message);
}

QString PromptRepository::resolveLinkTargetIdNoTransaction(const QString &id, QString *error_message) const
{
    QString current_id = id.trimmed();
    if (current_id.isEmpty()) {
        setError(error_message, QStringLiteral("Prompt id is empty."));
        return QString();
    }

    QSet<QString> visited;
    while (true) {
        if (visited.contains(current_id)) {
            setError(error_message, QStringLiteral("Circular prompt reference detected at %1.").arg(current_id));
            return QString();
        }
        visited.insert(current_id);

        QString link_error;
        const auto link = loadLinkForAlias(current_id, &link_error);
        if (!link_error.isEmpty()) {
            setError(error_message, link_error);
            return QString();
        }
        if (!link.has_value()) {
            return current_id;
        }
        if (link->target_prompt_id.trimmed().isEmpty()) {
            setError(error_message, QStringLiteral("Prompt reference target is empty for alias %1.").arg(current_id));
            return QString();
        }
        current_id = link->target_prompt_id.trimmed();
    }
}

bool PromptRepository::hasLinksToPrompt(const QString &target_id, QString *error_message) const
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }
    const QString safe_target_id = target_id.trimmed();
    if (safe_target_id.isEmpty()) {
        return false;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("SELECT 1 FROM prompt_links WHERE target_prompt_id = :target_prompt_id LIMIT 1"));
    query.bindValue(QStringLiteral(":target_prompt_id"), safe_target_id);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return false;
    }
    return query.next();
}

std::optional<PromptNode> PromptRepository::createLinkedNode(const QString &parent_id,
                                                            const QString &target_id,
                                                            const QString &alias_title,
                                                            QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return std::nullopt;
    }

    const QString safe_target_id = target_id.trimmed();
    if (safe_target_id.isEmpty()) {
        setError(error_message, QStringLiteral("Target prompt id is empty."));
        return std::nullopt;
    }

    QString resolve_error;
    const QString canonical_target_id = resolveLinkTargetId(safe_target_id, &resolve_error);
    if (canonical_target_id.isEmpty()) {
        setError(error_message, resolve_error.isEmpty() ? QStringLiteral("Could not resolve prompt reference target.") : resolve_error);
        return std::nullopt;
    }

    const auto target_node = loadNodeById(canonical_target_id, error_message);
    if (!target_node.has_value()) {
        return std::nullopt;
    }
    if (!target_node->deleted_at.isEmpty()) {
        setError(error_message, QStringLiteral("Cannot link to a prompt that is in Trash."));
        return std::nullopt;
    }

    const QString safe_parent_id = parent_id.trimmed();
    if (!safe_parent_id.isEmpty()) {
        const auto parent_node = loadNodeById(safe_parent_id, error_message);
        if (!parent_node.has_value()) {
            return std::nullopt;
        }
        if (!parent_node->deleted_at.isEmpty()) {
            setError(error_message, QStringLiteral("Cannot create a link under a prompt that is in Trash."));
            return std::nullopt;
        }

        QString subtree_error;
        const QStringList target_subtree_ids = subtreeIds(canonical_target_id, &subtree_error);
        if (!subtree_error.isEmpty()) {
            setError(error_message, subtree_error);
            return std::nullopt;
        }
        if (target_subtree_ids.contains(safe_parent_id)) {
            setError(error_message,
                     QStringLiteral("Cannot create a prompt reference under its own target subtree because the rendered prompt chain would be circular."));
            return std::nullopt;
        }
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return std::nullopt;
    }

    const QString alias_node_title = alias_title.trimmed().isEmpty()
        ? QStringLiteral("%1 Reference").arg(target_node->title)
        : alias_title.trimmed();
    const auto alias_node = createNode(safe_parent_id,
                                       alias_node_title,
                                       QString(),
                                       QStringLiteral("Reference to %1.").arg(target_node->title),
                                       QString(),
                                       error_message);
    if (!alias_node.has_value()) {
        rollbackTransaction();
        return std::nullopt;
    }

    const QString timestamp = nowUtcIso();
    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("INSERT INTO prompt_links(alias_prompt_id, target_prompt_id, created_at, updated_at) "
                                 "VALUES (:alias_prompt_id, :target_prompt_id, :created_at, :updated_at)"));
    query.bindValue(QStringLiteral(":alias_prompt_id"), alias_node->id);
    query.bindValue(QStringLiteral(":target_prompt_id"), canonical_target_id);
    query.bindValue(QStringLiteral(":created_at"), timestamp);
    query.bindValue(QStringLiteral(":updated_at"), timestamp);
    if (!query.exec()) {
        rollbackTransaction();
        setError(error_message, query.lastError().text());
        return std::nullopt;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return std::nullopt;
    }

    QString load_error;
    const auto loaded_alias = loadNodeById(alias_node->id, &load_error);
    if (!loaded_alias.has_value()) {
        setError(error_message, load_error);
        return std::nullopt;
    }
    return loaded_alias;
}

bool PromptRepository::unlinkNode(const QString &alias_id, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }

    const auto alias_node = loadNodeById(alias_id.trimmed(), error_message);
    if (!alias_node.has_value()) {
        return false;
    }
    if (!alias_node->isLinked()) {
        setError(error_message, QStringLiteral("Prompt is not a reference alias."));
        return false;
    }
    if (alias_node->hasBrokenLink()) {
        setError(error_message, QStringLiteral("Cannot materialize a broken prompt reference."));
        return false;
    }

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    if (!insertRevisionNoTransaction(*alias_node, QStringLiteral("Before unlinking prompt reference"), error_message)
        || !updateNodeNoRevision(alias_node->id,
                                 alias_node->title,
                                 alias_node->effectiveBody(),
                                 alias_node->effectiveDescription(),
                                 alias_node->effectiveTags(),
                                 error_message)) {
        rollbackTransaction();
        return false;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("DELETE FROM prompt_links WHERE alias_prompt_id = :alias_prompt_id"));
    query.bindValue(QStringLiteral(":alias_prompt_id"), alias_node->id);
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

bool PromptRepository::updateNodeLockState(const QString &id, bool locked, QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }
    if (id.isEmpty()) {
        setError(error_message, QStringLiteral("Cannot update lock state without a prompt id."));
        return false;
    }

    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("UPDATE prompt_nodes "
                                 "SET is_locked = :is_locked "
                                 "WHERE id = :id AND deleted_at IS NULL"));
    query.bindValue(QStringLiteral(":id"), id);
    query.bindValue(QStringLiteral(":is_locked"), locked ? 1 : 0);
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

    QSqlQuery delete_alias_links_query(database_manager_.database());
    delete_alias_links_query.prepare(QStringLiteral("DELETE FROM prompt_links WHERE alias_prompt_id IN (%1)")
                                         .arg(sqlPlaceholders(ids.size())));
    for (const QString &node_id : ids) {
        delete_alias_links_query.addBindValue(node_id);
    }
    if (!delete_alias_links_query.exec()) {
        rollbackTransaction();
        setError(error_message, delete_alias_links_query.lastError().text());
        return false;
    }

    QSqlQuery inbound_link_query(database_manager_.database());
    inbound_link_query.prepare(QStringLiteral("SELECT alias_prompt_id FROM prompt_links WHERE target_prompt_id IN (%1) LIMIT 1")
                                   .arg(sqlPlaceholders(ids.size())));
    for (const QString &node_id : ids) {
        inbound_link_query.addBindValue(node_id);
    }
    if (!inbound_link_query.exec()) {
        rollbackTransaction();
        setError(error_message, inbound_link_query.lastError().text());
        return false;
    }
    if (inbound_link_query.next()) {
        rollbackTransaction();
        setError(error_message,
                 QStringLiteral("Cannot permanently delete this prompt because another prompt links to it. Unlink or delete aliases first."));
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

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    QSqlQuery prompt_link_query(database_manager_.database());
    if (!prompt_link_query.exec(QStringLiteral("DELETE FROM prompt_links"))) {
        rollbackTransaction();
        setError(error_message, prompt_link_query.lastError().text());
        return false;
    }

    QSqlQuery prompt_tag_query(database_manager_.database());
    if (!prompt_tag_query.exec(QStringLiteral("DELETE FROM prompt_tags"))) {
        rollbackTransaction();
        setError(error_message, prompt_tag_query.lastError().text());
        return false;
    }

    QSqlQuery query(database_manager_.database());
    if (!query.exec(QStringLiteral("DELETE FROM prompt_nodes"))) {
        rollbackTransaction();
        setError(error_message, query.lastError().text());
        return false;
    }

    QSqlQuery tag_query(database_manager_.database());
    if (!tag_query.exec(QStringLiteral("DELETE FROM tags"))) {
        rollbackTransaction();
        setError(error_message, tag_query.lastError().text());
        return false;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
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
        const bool reopened = open(target_path, nullptr);
        static_cast<void>(reopened);
        return false;
    }

    bool copied = QFile::copy(source_path, target_path);
    if (!copied) {
        if (had_existing_database) {
            QFile::rename(backup_path, target_path);
        }
        const bool reopened = open(target_path, nullptr);
        static_cast<void>(reopened);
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
        const bool reopened = open(target_path, nullptr);
        static_cast<void>(reopened);
        setError(error_message, QStringLiteral("Imported database is not a valid Promout SQLite database: %1").arg(reopen_error));
        return false;
    }

    if (had_existing_database) {
        QFile::remove(backup_path);
    }
    return true;
}

bool PromptRepository::recordPromptUsageEvent(const QString &prompt_id,
                                              const QString &action,
                                              int text_chars,
                                              int estimated_tokens,
                                              QString *error_message)
{
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return false;
    }
    if (prompt_id.isEmpty()) {
        setError(error_message, QStringLiteral("Cannot record usage without prompt id."));
        return false;
    }

    const QString normalized_action = action.trimmed().isEmpty() ? QStringLiteral("copy") : action.trimmed();
    const int safe_chars = std::max(0, text_chars);
    const int safe_tokens = std::max(0, estimated_tokens);
    const QString timestamp = nowUtcIso();
    const QString event_date = timestamp.left(10);

    QString transaction_error;
    if (!beginTransaction(&transaction_error)) {
        setError(error_message, transaction_error);
        return false;
    }

    QSqlQuery event_query(database_manager_.database());
    event_query.prepare(QStringLiteral("INSERT INTO prompt_usage_events(prompt_id, action, text_chars, estimated_tokens, created_at) "
                                       "VALUES(:prompt_id, :action, :text_chars, :estimated_tokens, :created_at)"));
    event_query.bindValue(QStringLiteral(":prompt_id"), prompt_id);
    event_query.bindValue(QStringLiteral(":action"), normalized_action);
    event_query.bindValue(QStringLiteral(":text_chars"), safe_chars);
    event_query.bindValue(QStringLiteral(":estimated_tokens"), safe_tokens);
    event_query.bindValue(QStringLiteral(":created_at"), timestamp);
    if (!event_query.exec()) {
        rollbackTransaction();
        setError(error_message, event_query.lastError().text());
        return false;
    }

    QSqlQuery daily_query(database_manager_.database());
    daily_query.prepare(QStringLiteral("INSERT INTO prompt_usage_daily(event_date, prompt_id, action, uses, text_chars, estimated_tokens) "
                                       "VALUES(:event_date, :prompt_id, :action, 1, :text_chars, :estimated_tokens) "
                                       "ON CONFLICT(event_date, prompt_id, action) DO UPDATE SET "
                                       "uses = uses + 1, "
                                       "text_chars = text_chars + excluded.text_chars, "
                                       "estimated_tokens = estimated_tokens + excluded.estimated_tokens"));
    daily_query.bindValue(QStringLiteral(":event_date"), event_date);
    daily_query.bindValue(QStringLiteral(":prompt_id"), prompt_id);
    daily_query.bindValue(QStringLiteral(":action"), normalized_action);
    daily_query.bindValue(QStringLiteral(":text_chars"), safe_chars);
    daily_query.bindValue(QStringLiteral(":estimated_tokens"), safe_tokens);
    if (!daily_query.exec()) {
        rollbackTransaction();
        setError(error_message, daily_query.lastError().text());
        return false;
    }

    QSqlQuery totals_insert_query(database_manager_.database());
    if (!totals_insert_query.exec(QStringLiteral("INSERT INTO prompt_usage_totals(singleton_id, uses, text_chars, estimated_tokens) "
                                                 "VALUES(1, 0, 0, 0) ON CONFLICT(singleton_id) DO NOTHING"))) {
        rollbackTransaction();
        setError(error_message, totals_insert_query.lastError().text());
        return false;
    }

    QSqlQuery totals_query(database_manager_.database());
    totals_query.prepare(QStringLiteral("UPDATE prompt_usage_totals "
                                        "SET uses = uses + 1, "
                                        "text_chars = text_chars + :text_chars, "
                                        "estimated_tokens = estimated_tokens + :estimated_tokens "
                                        "WHERE singleton_id = 1"));
    totals_query.bindValue(QStringLiteral(":text_chars"), safe_chars);
    totals_query.bindValue(QStringLiteral(":estimated_tokens"), safe_tokens);
    if (!totals_query.exec()) {
        rollbackTransaction();
        setError(error_message, totals_query.lastError().text());
        return false;
    }

    if (!commitTransaction(&transaction_error)) {
        rollbackTransaction();
        setError(error_message, transaction_error);
        return false;
    }
    return true;
}

QVariantMap PromptRepository::loadGlobalUsageStats(QString *error_message) const
{
    QVariantMap stats;
    stats.insert(QStringLiteral("eventCount"), 0);
    stats.insert(QStringLiteral("copiedCharacters"), 0);
    stats.insert(QStringLiteral("copiedEstimatedTokens"), 0);

    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return stats;
    }

    QSqlQuery query(database_manager_.database());
    if (!query.exec(QStringLiteral("SELECT uses, text_chars, estimated_tokens "
                                   "FROM prompt_usage_totals WHERE singleton_id = 1"))) {
        setError(error_message, query.lastError().text());
        return stats;
    }
    if (!query.next()) {
        return stats;
    }

    stats.insert(QStringLiteral("eventCount"), query.value(0).toLongLong());
    stats.insert(QStringLiteral("copiedCharacters"), query.value(1).toLongLong());
    stats.insert(QStringLiteral("copiedEstimatedTokens"), query.value(2).toLongLong());
    return stats;
}

QVariantMap PromptRepository::loadLibraryContentStats(QString *error_message) const
{
    QVariantMap stats;
    stats.insert(QStringLiteral("promptCount"), 0);
    stats.insert(QStringLiteral("totalCharacters"), 0);
    stats.insert(QStringLiteral("totalEstimatedTokens"), 0);

    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return stats;
    }

    QSqlQuery query(database_manager_.database());
    if (!query.exec(QStringLiteral("SELECT COUNT(*), COALESCE(SUM(LENGTH(body)), 0) "
                                   "FROM prompt_nodes WHERE deleted_at IS NULL"))) {
        setError(error_message, query.lastError().text());
        return stats;
    }
    if (!query.next()) {
        return stats;
    }
    const qint64 count = query.value(0).toLongLong();
    const qint64 chars = query.value(1).toLongLong();
    stats.insert(QStringLiteral("promptCount"), count);
    stats.insert(QStringLiteral("totalCharacters"), chars);
    stats.insert(QStringLiteral("totalEstimatedTokens"), std::max<qint64>(0, (chars + 3) / 4));
    return stats;
}

QVariantList PromptRepository::loadPopularPromptStats(int limit, QString *error_message) const
{
    QVariantList items;
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return items;
    }

    const int bounded_limit = std::clamp(limit, 1, 50);
    QSqlQuery query(database_manager_.database());
    query.prepare(QStringLiteral("SELECT p.id, p.title, COALESCE(SUM(d.uses), 0) AS uses, "
                                 "COALESCE(SUM(d.estimated_tokens), 0) AS tokens, "
                                 "COALESCE(SUM(d.text_chars), 0) AS chars "
                                 "FROM prompt_usage_daily d "
                                 "JOIN prompt_nodes p ON p.id = d.prompt_id "
                                 "WHERE p.deleted_at IS NULL "
                                 "GROUP BY p.id, p.title "
                                 "ORDER BY uses DESC, tokens DESC, lower(p.title) "
                                 "LIMIT :limit"));
    query.bindValue(QStringLiteral(":limit"), bounded_limit);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return items;
    }

    while (query.next()) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), query.value(0).toString());
        item.insert(QStringLiteral("title"), query.value(1).toString());
        item.insert(QStringLiteral("uses"), query.value(2).toLongLong());
        item.insert(QStringLiteral("tokens"), query.value(3).toLongLong());
        item.insert(QStringLiteral("chars"), query.value(4).toLongLong());
        items.push_back(item);
    }
    return items;
}

QVariantList PromptRepository::loadUsageTimelineStats(const QString &bucket, int limit, QString *error_message) const
{
    QVariantList items;
    if (!database_manager_.isOpen()) {
        setError(error_message, QStringLiteral("Database is not open."));
        return items;
    }

    const QString normalized_bucket = bucket.trimmed().toLower();

    const int bounded_limit = std::clamp(limit, 1, 120);
    QSqlQuery query(database_manager_.database());
    const QString source_date = QStringLiteral("event_date");
    const QString bucket_expr = normalized_bucket == QStringLiteral("week")
                                    ? QStringLiteral("strftime('%Y-W%W', %1)").arg(source_date)
                                    : normalized_bucket == QStringLiteral("month")
                                          ? QStringLiteral("strftime('%Y-%m', %1)").arg(source_date)
                                          : source_date;
    const QString sql = QStringLiteral("SELECT %1 AS bucket, COALESCE(SUM(uses), 0) AS uses, "
                                       "COALESCE(SUM(estimated_tokens), 0) AS tokens, "
                                       "COALESCE(SUM(text_chars), 0) AS chars "
                                       "FROM prompt_usage_daily "
                                       "GROUP BY bucket "
                                       "ORDER BY bucket DESC "
                                       "LIMIT :limit")
                            .arg(bucket_expr);
    query.prepare(sql);
    query.bindValue(QStringLiteral(":limit"), bounded_limit);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return items;
    }

    while (query.next()) {
        QVariantMap item;
        item.insert(QStringLiteral("bucket"), query.value(0).toString());
        item.insert(QStringLiteral("uses"), query.value(1).toLongLong());
        item.insert(QStringLiteral("tokens"), query.value(2).toLongLong());
        item.insert(QStringLiteral("chars"), query.value(3).toLongLong());
        items.push_back(item);
    }
    return items;
}

QStringList PromptRepository::searchPromptIdsWithFts5(const QStringList &tokens, bool include_trashed, QString *error_message) const
{
    const QString fts_query = fts5QueryFromTokens(tokens);
    if (fts_query.isEmpty()) {
        return {};
    }

    QSqlQuery query(database_manager_.database());
    query.setForwardOnly(true);
    query.prepare(QStringLiteral("SELECT p.id "
                                 "FROM prompt_nodes_fts "
                                 "JOIN prompt_nodes p ON p.id = prompt_nodes_fts.prompt_id "
                                 "WHERE prompt_nodes_fts MATCH :query "
                                 "AND (:include_trashed = 1 OR p.deleted_at IS NULL) "
                                 "ORDER BY bm25(prompt_nodes_fts), lower(p.title), p.updated_at DESC, p.id"));
    query.bindValue(QStringLiteral(":query"), fts_query);
    query.bindValue(QStringLiteral(":include_trashed"), include_trashed ? 1 : 0);

    QStringList ids;
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return ids;
    }

    while (query.next()) {
        ids.push_back(query.value(0).toString());
    }

    if (!ids.isEmpty()) {
        QSqlQuery alias_query(database_manager_.database());
        alias_query.prepare(QStringLiteral("SELECT pl.alias_prompt_id "
                                           "FROM prompt_links pl "
                                           "JOIN prompt_nodes a ON a.id = pl.alias_prompt_id "
                                           "WHERE pl.target_prompt_id IN (%1) "
                                           "AND (? = 1 OR a.deleted_at IS NULL) "
                                           "ORDER BY lower(a.title), a.updated_at DESC, a.id")
                                .arg(sqlPlaceholders(ids.size())));
        for (const QString &id : ids) {
            alias_query.addBindValue(id);
        }
        alias_query.addBindValue(include_trashed ? 1 : 0);
        if (!alias_query.exec()) {
            setError(error_message, alias_query.lastError().text());
            return ids;
        }
        QSet<QString> seen;
        for (const QString &existing_id : ids) {
            seen.insert(existing_id);
        }
        while (alias_query.next()) {
            const QString alias_id = alias_query.value(0).toString();
            if (!seen.contains(alias_id)) {
                seen.insert(alias_id);
                ids.push_back(alias_id);
            }
        }
    }
    return ids;
}

QStringList PromptRepository::searchPromptIdsWithFallback(const QStringList &tokens, bool include_trashed, QString *error_message) const
{
    if (tokens.isEmpty()) {
        return {};
    }

    QStringList ids;
    QVector<PromptNode> nodes;
    QString load_error;
    const QVector<PromptNode> active_nodes = loadNodes(&load_error);
    if (!load_error.isEmpty()) {
        setError(error_message, load_error);
        return ids;
    }
    nodes = active_nodes;

    if (include_trashed) {
        load_error.clear();
        const QVector<PromptNode> trashed_nodes = loadTrashedNodes(&load_error);
        if (!load_error.isEmpty()) {
            setError(error_message, load_error);
            return ids;
        }
        nodes += trashed_nodes;
    }

    QVector<PromptNode> matches;
    matches.reserve(nodes.size());
    for (const PromptNode &node : nodes) {
        const QString haystack = searchableTextForNode(node);
        bool matched = true;
        for (const QString &token : tokens) {
            if (!haystack.contains(token)) {
                matched = false;
                break;
            }
        }
        if (matched) {
            matches.push_back(node);
        }
    }

    std::sort(matches.begin(), matches.end(), [](const PromptNode &left, const PromptNode &right) {
        const int title_compare = QString::localeAwareCompare(left.title, right.title);
        if (title_compare != 0) {
            return title_compare < 0;
        }
        if (left.updated_at != right.updated_at) {
            return left.updated_at > right.updated_at;
        }
        return left.id < right.id;
    });

    ids.reserve(matches.size());
    for (const PromptNode &node : matches) {
        ids.push_back(node.id);
    }
    return ids;
}


std::optional<QString> PromptRepository::ensureTagNoTransaction(const QString &tag_name, QString *error_message)
{
    const QString normalized_name = normalizeTagName(tag_name);
    const QString key = normalized_name.toCaseFolded();
    if (normalized_name.isEmpty()) {
        setError(error_message, QStringLiteral("Tag name is empty."));
        return std::nullopt;
    }

    QSqlQuery select_query(database_manager_.database());
    select_query.prepare(QStringLiteral("SELECT id FROM tags WHERE normalized_name = :normalized_name"));
    select_query.bindValue(QStringLiteral(":normalized_name"), key);
    if (!select_query.exec()) {
        setError(error_message, select_query.lastError().text());
        return std::nullopt;
    }
    if (select_query.next()) {
        return select_query.value(0).toString();
    }

    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString timestamp = nowUtcIso();
    QSqlQuery insert_query(database_manager_.database());
    insert_query.prepare(QStringLiteral("INSERT INTO tags(id, name, normalized_name, created_at, updated_at) "
                                        "VALUES(:id, :name, :normalized_name, :created_at, :updated_at)"));
    insert_query.bindValue(QStringLiteral(":id"), id);
    insert_query.bindValue(QStringLiteral(":name"), normalized_name);
    insert_query.bindValue(QStringLiteral(":normalized_name"), key);
    insert_query.bindValue(QStringLiteral(":created_at"), timestamp);
    insert_query.bindValue(QStringLiteral(":updated_at"), timestamp);
    if (!insert_query.exec()) {
        setError(error_message, insert_query.lastError().text());
        return std::nullopt;
    }
    return id;
}

bool PromptRepository::setPromptTagsNoTransaction(const QString &prompt_id,
                                                  const QString &tags,
                                                  const QString &timestamp,
                                                  bool touch_updated_at,
                                                  QString *error_message)
{
    if (prompt_id.isEmpty()) {
        setError(error_message, QStringLiteral("Prompt id is empty."));
        return false;
    }

    QSqlQuery delete_query(database_manager_.database());
    delete_query.prepare(QStringLiteral("DELETE FROM prompt_tags WHERE prompt_id = :prompt_id"));
    delete_query.bindValue(QStringLiteral(":prompt_id"), prompt_id);
    if (!delete_query.exec()) {
        setError(error_message, delete_query.lastError().text());
        return false;
    }

    const QStringList tag_names = normalizedTagNamesFromCsv(tags);
    for (const QString &tag_name : tag_names) {
        const auto tag_id = ensureTagNoTransaction(tag_name, error_message);
        if (!tag_id.has_value()) {
            return false;
        }

        QSqlQuery link_query(database_manager_.database());
        link_query.prepare(QStringLiteral("INSERT OR IGNORE INTO prompt_tags(prompt_id, tag_id) VALUES(:prompt_id, :tag_id)"));
        link_query.bindValue(QStringLiteral(":prompt_id"), prompt_id);
        link_query.bindValue(QStringLiteral(":tag_id"), *tag_id);
        if (!link_query.exec()) {
            setError(error_message, link_query.lastError().text());
            return false;
        }
    }

    QSqlQuery cache_query(database_manager_.database());
    if (touch_updated_at) {
        cache_query.prepare(QStringLiteral("UPDATE prompt_nodes SET tags = :tags, updated_at = :updated_at WHERE id = :id"));
        cache_query.bindValue(QStringLiteral(":updated_at"), timestamp);
    } else {
        cache_query.prepare(QStringLiteral("UPDATE prompt_nodes SET tags = :tags WHERE id = :id"));
    }
    cache_query.bindValue(QStringLiteral(":id"), prompt_id);
    cache_query.bindValue(QStringLiteral(":tags"), tagCsvForStorage(tag_names));
    if (!cache_query.exec()) {
        setError(error_message, cache_query.lastError().text());
        return false;
    }
    if (cache_query.numRowsAffected() == 0) {
        setError(error_message, QStringLiteral("Prompt node does not exist: %1").arg(prompt_id));
        return false;
    }

    return true;
}

bool PromptRepository::refreshTagCacheForPromptsNoTransaction(const QStringList &prompt_ids,
                                                              const QString &timestamp,
                                                              bool touch_updated_at,
                                                              QString *error_message)
{
    const QStringList ids = sortedUniqueIds(prompt_ids);
    for (const QString &prompt_id : ids) {
        QSqlQuery tags_query(database_manager_.database());
        tags_query.setForwardOnly(true);
        tags_query.prepare(QStringLiteral("SELECT t.name "
                                          "FROM prompt_tags pt "
                                          "JOIN tags t ON t.id = pt.tag_id "
                                          "WHERE pt.prompt_id = :prompt_id "
                                          "ORDER BY lower(t.name), t.name"));
        tags_query.bindValue(QStringLiteral(":prompt_id"), prompt_id);
        if (!tags_query.exec()) {
            setError(error_message, tags_query.lastError().text());
            return false;
        }

        QStringList tag_names;
        while (tags_query.next()) {
            tag_names.push_back(tags_query.value(0).toString());
        }

        QSqlQuery update_query(database_manager_.database());
        if (touch_updated_at) {
            update_query.prepare(QStringLiteral("UPDATE prompt_nodes SET tags = :tags, updated_at = :updated_at WHERE id = :id"));
            update_query.bindValue(QStringLiteral(":updated_at"), timestamp);
        } else {
            update_query.prepare(QStringLiteral("UPDATE prompt_nodes SET tags = :tags WHERE id = :id"));
        }
        update_query.bindValue(QStringLiteral(":id"), prompt_id);
        update_query.bindValue(QStringLiteral(":tags"), tagCsvForStorage(tag_names));
        if (!update_query.exec()) {
            setError(error_message, update_query.lastError().text());
            return false;
        }
    }
    return true;
}

QStringList PromptRepository::promptIdsForTagIdNoTransaction(const QString &tag_id, bool include_trashed, QString *error_message) const
{
    QStringList ids;
    if (tag_id.isEmpty()) {
        return ids;
    }

    QSqlQuery query(database_manager_.database());
    query.setForwardOnly(true);
    query.prepare(QStringLiteral("SELECT p.id "
                                 "FROM prompt_nodes p "
                                 "JOIN prompt_tags pt ON pt.prompt_id = p.id "
                                 "WHERE pt.tag_id = :tag_id %1 "
                                 "ORDER BY p.id")
                      .arg(include_trashed ? QString() : QStringLiteral("AND p.deleted_at IS NULL")));
    query.bindValue(QStringLiteral(":tag_id"), tag_id);
    if (!query.exec()) {
        setError(error_message, query.lastError().text());
        return ids;
    }
    while (query.next()) {
        ids.push_back(query.value(0).toString());
    }
    return ids;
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
