#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QUuid>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

#include <algorithm>
#include <optional>
#include <QtTest/QTest>

#include "prompt/promptrepository.h"
#include "prompt/promptmarkdownworkspace.h"
#include "prompt/promptcontroller.h"
#include "prompt/promptgraphmodel.h"


namespace
{
bool executeLegacySql(QSqlQuery &query, const QString &sql, QString *error_message)
{
    if (!query.exec(sql)) {
        if (error_message != nullptr) {
            *error_message = query.lastError().text();
        }
        return false;
    }
    return true;
}

bool createLegacyDatabaseWithoutMigrationMetadata(const QString &database_path, QString *error_message)
{
    const QString connection_name = QStringLiteral("legacy-test-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    {
        QSqlDatabase database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection_name);
        database.setDatabaseName(database_path);
        if (!database.open()) {
            if (error_message != nullptr) {
                *error_message = database.lastError().text();
            }
            return false;
        }

        QSqlQuery query(database);
        if (!executeLegacySql(query, QStringLiteral("PRAGMA foreign_keys = ON"), error_message)
            || !executeLegacySql(query,
                                 QStringLiteral("CREATE TABLE prompt_nodes ("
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
            || !executeLegacySql(query,
                                 QStringLiteral("INSERT INTO prompt_nodes "
                                                "(id, parent_id, title, body, description, tags, sort_order, created_at, updated_at) "
                                                "VALUES ('legacy-root', NULL, 'Legacy Root', 'Legacy body', 'Legacy description', 'legacy,old', 0, "
                                                "'2025-01-01T00:00:00.000Z', '2025-01-02T00:00:00.000Z')"),
                                 error_message)) {
            database.close();
            return false;
        }
        database.close();
    }
    QSqlDatabase::removeDatabase(connection_name);
    return true;
}

std::optional<PromptNode> findPromptNode(const QVector<PromptNode> &nodes, const QString &id)
{
    const auto iter = std::find_if(nodes.cbegin(), nodes.cend(), [&](const PromptNode &node) {
        return node.id == id;
    });
    if (iter == nodes.cend()) {
        return std::nullopt;
    }
    return *iter;
}

bool createFutureSchemaDatabase(const QString &database_path, QString *error_message)
{
    const QString connection_name = QStringLiteral("future-schema-test-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    {
        QSqlDatabase database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection_name);
        database.setDatabaseName(database_path);
        if (!database.open()) {
            if (error_message != nullptr) {
                *error_message = database.lastError().text();
            }
            return false;
        }
        QSqlQuery query(database);
        if (!executeLegacySql(query, QStringLiteral("CREATE TABLE app_metadata (key TEXT PRIMARY KEY, value TEXT NOT NULL)"), error_message)
            || !executeLegacySql(query, QStringLiteral("INSERT INTO app_metadata(key, value) VALUES('schema_version', '999')"), error_message)) {
            database.close();
            return false;
        }
        database.close();
    }
    QSqlDatabase::removeDatabase(connection_name);
    return true;
}
} // namespace

class PromptRepositoryTest final : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void createsUpdatesAndDeletesPromptTree();
    void createsRootPromptWithEmptyTags();
    void freshDatabaseInitializesMigrationMetadata();
    void migratesLegacyDatabaseAndCreatesBackup();
    void tagOperationsRenameMergeDeleteAndSynchronizePromptCaches();
    void truePromptLinksAliasAndUnlink();
    void truePromptLinksProtectOriginalAndAvoidAliasChains();
    void rejectsFutureSchemaVersion();
    void markdownWorkspaceRoundTripPreservesHierarchyAndMetadata();
    void subtreeCopyRollsBackPartialInsertOnFailure();
    void softDeleteRestoreAndPermanentDeleteSubtree();
    void controllerUndoRedoCreateAndSoftDelete();
    void controllerUndoRedoEditMoveDuplicateCopyRestoreAndOverviewPosition();
    void revisionHistoryCreatesAndRestoresPreviousState();
    void fullTextSearchFindsFieldsAndStaysSynchronizedWhenAvailable();
    void fallbackSearchFindsFieldsAndExcludesTrashedPrompts();
    void usageAnalyticsRecordsAndAggregates();
};

void PromptRepositoryTest::createsUpdatesAndDeletesPromptTree()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("promout-test.sqlite3")), &error_message),
             qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));
    QCOMPARE(repository.nodeCount(&error_message), 0);

    const auto root = repository.createNode(QString(),
                                            QStringLiteral("Root"),
                                            QStringLiteral("Root body"),
                                            QStringLiteral("Root description"),
                                            QStringLiteral("root"),
                                            &error_message);
    QVERIFY2(root.has_value(), qPrintable(error_message));

    const auto child = repository.createNode(root->id,
                                             QStringLiteral("Child"),
                                             QStringLiteral("Child body"),
                                             QStringLiteral("Child description"),
                                             QStringLiteral("child"),
                                             &error_message);
    QVERIFY2(child.has_value(), qPrintable(error_message));

    QVector<PromptNode> nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(nodes.size(), 2);

    QVERIFY2(repository.updateNode(child->id,
                                   QStringLiteral("Updated Child"),
                                   QStringLiteral("Updated body"),
                                   QStringLiteral("Updated description"),
                                   QStringLiteral("updated,child"),
                                   &error_message),
             qPrintable(error_message));
    QVERIFY2(repository.updateNodeMapPosition(child->id, 120, 240, &error_message), qPrintable(error_message));

    nodes = repository.loadNodes(&error_message);
    const auto updated = std::find_if(nodes.cbegin(), nodes.cend(), [&](const PromptNode &node) {
        return node.id == child->id;
    });
    QVERIFY(updated != nodes.cend());
    QCOMPARE(updated->title, QStringLiteral("Updated Child"));
    QCOMPARE(updated->body, QStringLiteral("Updated body"));
    QCOMPARE(updated->map_x, 120);
    QCOMPARE(updated->map_y, 240);

    QVERIFY2(repository.removeNode(root->id, &error_message), qPrintable(error_message));
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(nodes.size(), 0);
    QCOMPARE(repository.trashCount(&error_message), 2);
}



void PromptRepositoryTest::createsRootPromptWithEmptyTags()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("empty-tags.sqlite3")), &error_message),
             qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));

    const auto root = repository.createNode(QString(),
                                            QString(),
                                            QStringLiteral("Write your prompt here."),
                                            QString(),
                                            QString(),
                                            &error_message);
    QVERIFY2(root.has_value(), qPrintable(error_message));
    QCOMPARE(root->parent_id, QString());
    QCOMPARE(root->title, QStringLiteral("Untitled prompt"));
    QCOMPARE(root->tags, QStringLiteral(""));
    QVERIFY(!root->tags.isNull());

    const QVector<PromptNode> nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(nodes.size(), 1);
    QCOMPARE(nodes.first().tags, QStringLiteral(""));
    QVERIFY(!nodes.first().tags.isNull());

}

void PromptRepositoryTest::freshDatabaseInitializesMigrationMetadata()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("fresh.sqlite3")), &error_message), qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));
    QCOMPARE(repository.schemaVersion(&error_message), PromptRepository::targetSchemaVersion());
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(repository.nodeCount(&error_message), 0);
}

void PromptRepositoryTest::migratesLegacyDatabaseAndCreatesBackup()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    const QString database_path = temporary_dir.filePath(QStringLiteral("legacy.sqlite3"));
    QString error_message;
    QVERIFY2(createLegacyDatabaseWithoutMigrationMetadata(database_path, &error_message), qPrintable(error_message));

    PromptRepository repository;
    QVERIFY2(repository.open(database_path, &error_message), qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));
    QCOMPARE(repository.schemaVersion(&error_message), PromptRepository::targetSchemaVersion());

    const QVector<PromptNode> nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(nodes.size(), 1);
    QCOMPARE(nodes.first().id, QStringLiteral("legacy-root"));
    QCOMPARE(nodes.first().title, QStringLiteral("Legacy Root"));
    QCOMPARE(nodes.first().map_x, -1);
    QCOMPARE(nodes.first().map_y, -1);
    QCOMPARE(nodes.first().tags, QStringLiteral("legacy,old"));

    const QStringList expected_migrated_tags{QStringLiteral("legacy"), QStringLiteral("old")};
    QCOMPARE(repository.loadTagNames(&error_message), expected_migrated_tags);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    const QStringList expected_legacy_ids{QStringLiteral("legacy-root")};
    QCOMPARE(repository.promptIdsForTag(QStringLiteral("#legacy"), &error_message), expected_legacy_ids);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));

    const QString check_connection_name = QStringLiteral("tag-migration-check-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    {
        QSqlDatabase check_database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), check_connection_name);
        check_database.setDatabaseName(database_path);
        QVERIFY2(check_database.open(), qPrintable(check_database.lastError().text()));
        QSqlQuery check_query(check_database);
        QVERIFY2(check_query.exec(QStringLiteral("SELECT COUNT(*) FROM tags")), qPrintable(check_query.lastError().text()));
        QVERIFY(check_query.next());
        QCOMPARE(check_query.value(0).toInt(), 2);
        QVERIFY2(check_query.exec(QStringLiteral("SELECT COUNT(*) FROM prompt_tags")), qPrintable(check_query.lastError().text()));
        QVERIFY(check_query.next());
        QCOMPARE(check_query.value(0).toInt(), 2);
        check_database.close();
    }
    QSqlDatabase::removeDatabase(check_connection_name);

    const QStringList backup_files = QDir(temporary_dir.path()).entryList(
        QStringList{QStringLiteral("legacy.sqlite3.migration-v0-to-v%1-*.bak").arg(PromptRepository::targetSchemaVersion())},
        QDir::Files);
    QCOMPARE(backup_files.size(), 1);
}


void PromptRepositoryTest::tagOperationsRenameMergeDeleteAndSynchronizePromptCaches()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("tags.sqlite3")), &error_message), qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));

    const auto first = repository.createNode(QString(),
                                             QStringLiteral("First"),
                                             QStringLiteral("First body"),
                                             QStringLiteral("First description"),
                                             QStringLiteral("Alpha, beta, #alpha"),
                                             &error_message);
    QVERIFY2(first.has_value(), qPrintable(error_message));

    const auto second = repository.createNode(QString(),
                                              QStringLiteral("Second"),
                                              QStringLiteral("Second body"),
                                              QStringLiteral("Second description"),
                                              QStringLiteral("beta,gamma"),
                                              &error_message);
    QVERIFY2(second.has_value(), qPrintable(error_message));

    const QStringList expected_initial_tags{QStringLiteral("Alpha"), QStringLiteral("beta"), QStringLiteral("gamma")};
    QCOMPARE(repository.loadTagNames(&error_message), expected_initial_tags);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));

    QVERIFY2(repository.renameTag(QStringLiteral("beta"), QStringLiteral("Delta"), &error_message), qPrintable(error_message));
    const QStringList expected_renamed_tags{QStringLiteral("Alpha"), QStringLiteral("Delta"), QStringLiteral("gamma")};
    QCOMPARE(repository.loadTagNames(&error_message), expected_renamed_tags);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));

    QStringList delta_ids = repository.promptIdsForTag(QStringLiteral("#delta"), &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    std::sort(delta_ids.begin(), delta_ids.end());
    QStringList expected_delta_ids{first->id, second->id};
    std::sort(expected_delta_ids.begin(), expected_delta_ids.end());
    QCOMPARE(delta_ids, expected_delta_ids);

    QVector<PromptNode> nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    auto first_node = findPromptNode(nodes, first->id);
    auto second_node = findPromptNode(nodes, second->id);
    QVERIFY(first_node.has_value());
    QVERIFY(second_node.has_value());
    QCOMPARE(first_node->tags, QStringLiteral("Alpha,Delta"));
    QCOMPARE(second_node->tags, QStringLiteral("Delta,gamma"));

    error_message.clear();
    QVERIFY(!repository.renameTag(QStringLiteral("Alpha"), QStringLiteral("delta"), &error_message));
    QVERIFY2(error_message.contains(QStringLiteral("already exists")), qPrintable(error_message));
    error_message.clear();

    QVERIFY2(repository.mergeTags(QStringLiteral("gamma"), QStringLiteral("Delta"), &error_message), qPrintable(error_message));
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    first_node = findPromptNode(nodes, first->id);
    second_node = findPromptNode(nodes, second->id);
    QVERIFY(first_node.has_value());
    QVERIFY(second_node.has_value());
    QCOMPARE(first_node->tags, QStringLiteral("Alpha,Delta"));
    QCOMPARE(second_node->tags, QStringLiteral("Delta"));
    const QStringList expected_merged_tags{QStringLiteral("Alpha"), QStringLiteral("Delta")};
    QCOMPARE(repository.loadTagNames(&error_message), expected_merged_tags);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));

    QVERIFY2(repository.deleteTag(QStringLiteral("Delta"), &error_message), qPrintable(error_message));
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    first_node = findPromptNode(nodes, first->id);
    second_node = findPromptNode(nodes, second->id);
    QVERIFY(first_node.has_value());
    QVERIFY(second_node.has_value());
    QCOMPARE(first_node->tags, QStringLiteral("Alpha"));
    QCOMPARE(second_node->tags, QString());
    const QStringList expected_deleted_tags{QStringLiteral("Alpha")};
    QCOMPARE(repository.loadTagNames(&error_message), expected_deleted_tags);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));

    const QStringList fallback_ids = repository.searchPromptIds(QStringLiteral("Delta"), PromptRepository::SearchBackend::Fallback, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QVERIFY(fallback_ids.isEmpty());
}


void PromptRepositoryTest::truePromptLinksAliasAndUnlink()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("links.sqlite3")), &error_message),
             qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));

    const auto original = repository.createNode(QString(),
                                                QStringLiteral("Original"),
                                                QStringLiteral("Original body"),
                                                QStringLiteral("Original description"),
                                                QStringLiteral("linked,source"),
                                                &error_message);
    QVERIFY2(original.has_value(), qPrintable(error_message));

    const auto parent = repository.createNode(QString(),
                                             QStringLiteral("Reference Parent"),
                                             QStringLiteral("Parent body"),
                                             QString(),
                                             QString(),
                                             &error_message);
    QVERIFY2(parent.has_value(), qPrintable(error_message));

    const auto alias = repository.createLinkedNode(parent->id,
                                                  original->id,
                                                  QStringLiteral("Original Alias"),
                                                  &error_message);
    QVERIFY2(alias.has_value(), qPrintable(error_message));
    QVERIFY(alias->isLinked());
    QCOMPARE(alias->link_target_id, original->id);
    QCOMPARE(alias->effectiveBody(), QStringLiteral("Original body"));
    QCOMPARE(alias->effectiveDescription(), QStringLiteral("Original description"));
    QCOMPARE(alias->effectiveTags(), QStringLiteral("linked,source"));

    QVERIFY2(repository.updateNode(original->id,
                                   QStringLiteral("Original"),
                                   QStringLiteral("Updated original body"),
                                   QStringLiteral("Updated original description"),
                                   QStringLiteral("updated"),
                                   &error_message),
             qPrintable(error_message));

    QVector<PromptNode> nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    const auto updated_alias = findPromptNode(nodes, alias->id);
    QVERIFY(updated_alias.has_value());
    QCOMPARE(updated_alias->effectiveBody(), QStringLiteral("Updated original body"));
    QCOMPARE(updated_alias->effectiveTags(), QStringLiteral("updated"));

    QVERIFY2(repository.unlinkNode(alias->id, &error_message), qPrintable(error_message));
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    const auto unlinked = findPromptNode(nodes, alias->id);
    QVERIFY(unlinked.has_value());
    QVERIFY(!unlinked->isLinked());
    QCOMPARE(unlinked->body, QStringLiteral("Updated original body"));
    QCOMPARE(unlinked->description, QStringLiteral("Updated original description"));
    QCOMPARE(unlinked->tags, QStringLiteral("updated"));
    QVERIFY(!repository.hasLinksToPrompt(original->id, &error_message));
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
}

void PromptRepositoryTest::truePromptLinksProtectOriginalAndAvoidAliasChains()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("link-protection.sqlite3")), &error_message),
             qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));

    const auto original = repository.createNode(QString(),
                                                QStringLiteral("Original"),
                                                QStringLiteral("Original body"),
                                                QString(),
                                                QStringLiteral("source"),
                                                &error_message);
    QVERIFY2(original.has_value(), qPrintable(error_message));

    const auto parent = repository.createNode(QString(),
                                             QStringLiteral("Parent"),
                                             QStringLiteral("Parent body"),
                                             QString(),
                                             QString(),
                                             &error_message);
    QVERIFY2(parent.has_value(), qPrintable(error_message));

    const auto child_of_original = repository.createNode(original->id,
                                                        QStringLiteral("Child of Original"),
                                                        QStringLiteral("Child body"),
                                                        QString(),
                                                        QString(),
                                                        &error_message);
    QVERIFY2(child_of_original.has_value(), qPrintable(error_message));

    error_message.clear();
    const auto circular_alias = repository.createLinkedNode(child_of_original->id,
                                                           original->id,
                                                           QStringLiteral("Circular Alias"),
                                                           &error_message);
    QVERIFY(!circular_alias.has_value());
    QVERIFY2(error_message.contains(QStringLiteral("circular")), qPrintable(error_message));
    error_message.clear();

    const auto alias = repository.createLinkedNode(parent->id,
                                                  original->id,
                                                  QStringLiteral("Alias"),
                                                  &error_message);
    QVERIFY2(alias.has_value(), qPrintable(error_message));
    QVERIFY2(repository.hasLinksToPrompt(original->id, &error_message), qPrintable(error_message));

    error_message.clear();
    QVERIFY(!repository.permanentlyRemoveNode(original->id, &error_message));
    QVERIFY2(error_message.contains(QStringLiteral("links to it")), qPrintable(error_message));
    error_message.clear();

    const auto alias_of_alias = repository.createLinkedNode(parent->id,
                                                           alias->id,
                                                           QStringLiteral("Alias of Alias"),
                                                           &error_message);
    QVERIFY2(alias_of_alias.has_value(), qPrintable(error_message));
    QVERIFY(alias_of_alias->isLinked());
    QCOMPARE(alias_of_alias->link_target_id, original->id);
}

void PromptRepositoryTest::rejectsFutureSchemaVersion()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    const QString database_path = temporary_dir.filePath(QStringLiteral("future.sqlite3"));
    QString error_message;
    QVERIFY2(createFutureSchemaDatabase(database_path, &error_message), qPrintable(error_message));

    PromptRepository repository;
    QVERIFY2(repository.open(database_path, &error_message), qPrintable(error_message));
    QVERIFY(!repository.initializeSchema(&error_message));
    QVERIFY2(error_message.contains(QStringLiteral("newer than this Promout build supports")), qPrintable(error_message));
}

void PromptRepositoryTest::markdownWorkspaceRoundTripPreservesHierarchyAndMetadata()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository source_repository;
    QVERIFY2(source_repository.open(temporary_dir.filePath(QStringLiteral("source.sqlite3")), &error_message),
             qPrintable(error_message));
    QVERIFY2(source_repository.initializeSchema(&error_message), qPrintable(error_message));

    const auto root = source_repository.createNodeWithMetadata(QStringLiteral("root-id"),
                                                               QString(),
                                                               QStringLiteral("Root Prompt"),
                                                               QStringLiteral("# Root body\n\nUse this first."),
                                                               QStringLiteral("Root description"),
                                                               QStringLiteral("alpha,beta"),
                                                               0,
                                                               120,
                                                               240,
                                                               QStringLiteral("2025-01-01T00:00:00.000Z"),
                                                               QStringLiteral("2025-01-02T00:00:00.000Z"),
                                                               &error_message);
    QVERIFY2(root.has_value(), qPrintable(error_message));

    const auto child = source_repository.createNodeWithMetadata(QStringLiteral("child-id"),
                                                                root->id,
                                                                QStringLiteral("Child Prompt"),
                                                                QStringLiteral("Child body"),
                                                                QStringLiteral("Child description"),
                                                                QStringLiteral("gamma"),
                                                                1,
                                                                -1,
                                                                -1,
                                                                QStringLiteral("2025-01-03T00:00:00.000Z"),
                                                                QStringLiteral("2025-01-04T00:00:00.000Z"),
                                                                &error_message);
    QVERIFY2(child.has_value(), qPrintable(error_message));

    const QString export_dir = temporary_dir.filePath(QStringLiteral("markdown-workspace"));
    QVERIFY2(PromptMarkdownWorkspace::exportLibraryToFolder(source_repository.loadNodes(&error_message), export_dir, &error_message),
             qPrintable(error_message));
    QVERIFY2(QFileInfo::exists(QDir(export_dir).filePath(QStringLiteral("000-root-prompt--root-id/prompt.md"))),
             "Expected deterministic root prompt.md export path.");

    PromptRepository target_repository;
    QVERIFY2(target_repository.open(temporary_dir.filePath(QStringLiteral("target.sqlite3")), &error_message),
             qPrintable(error_message));
    QVERIFY2(target_repository.initializeSchema(&error_message), qPrintable(error_message));

    const PromptMarkdownWorkspace::ImportResult result = PromptMarkdownWorkspace::importFolder(
        export_dir, target_repository, PromptMarkdownWorkspace::ImportMode::ReplaceLibrary, QString(), &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(result.created, 2);

    const QVector<PromptNode> imported_nodes = target_repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(imported_nodes.size(), 2);

    auto find_node = [&](const QString &id) {
        return std::find_if(imported_nodes.cbegin(), imported_nodes.cend(), [&](const PromptNode &node) {
            return node.id == id;
        });
    };

    const auto imported_root = find_node(QStringLiteral("root-id"));
    QVERIFY(imported_root != imported_nodes.cend());
    QCOMPARE(imported_root->title, QStringLiteral("Root Prompt"));
    QCOMPARE(imported_root->description, QStringLiteral("Root description"));
    QCOMPARE(imported_root->tags, QStringLiteral("alpha,beta"));
    QCOMPARE(imported_root->map_x, 120);
    QCOMPARE(imported_root->map_y, 240);

    const auto imported_child = find_node(QStringLiteral("child-id"));
    QVERIFY(imported_child != imported_nodes.cend());
    QCOMPARE(imported_child->parent_id, QStringLiteral("root-id"));
    QCOMPARE(imported_child->body, QStringLiteral("Child body\n"));
}


void PromptRepositoryTest::subtreeCopyRollsBackPartialInsertOnFailure()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    const QString database_path = temporary_dir.filePath(QStringLiteral("copy-rollback.sqlite3"));
    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(database_path, &error_message), qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));

    const auto root = repository.createNode(QString(),
                                            QStringLiteral("Root"),
                                            QStringLiteral("Root body"),
                                            QStringLiteral("Root description"),
                                            QStringLiteral("root"),
                                            &error_message);
    QVERIFY2(root.has_value(), qPrintable(error_message));

    const auto child = repository.createNode(root->id,
                                             QStringLiteral("Child"),
                                             QStringLiteral("Child body"),
                                             QStringLiteral("Child description"),
                                             QStringLiteral("child"),
                                             &error_message);
    QVERIFY2(child.has_value(), qPrintable(error_message));
    QCOMPARE(repository.nodeCount(&error_message), 2);

    const QString connection_name = QStringLiteral("copy-rollback-trigger-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    {
        QSqlDatabase database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection_name);
        database.setDatabaseName(database_path);
        QVERIFY2(database.open(), qPrintable(database.lastError().text()));
        QSqlQuery query(database);
        QVERIFY2(executeLegacySql(query,
                                  QStringLiteral("CREATE TRIGGER fail_child_copy "
                                                 "BEFORE INSERT ON prompt_nodes "
                                                 "WHEN NEW.title = 'Child' "
                                                 "BEGIN SELECT RAISE(ABORT, 'forced child copy failure'); END"),
                                  &error_message),
                 qPrintable(error_message));
        database.close();
    }
    QSqlDatabase::removeDatabase(connection_name);

    error_message.clear();
    const auto copied = repository.copySubtree(root->id, QString(), QStringLiteral("Root Copy"), &error_message);
    QVERIFY(!copied.has_value());
    QVERIFY2(error_message.contains(QStringLiteral("forced child copy failure")), qPrintable(error_message));
    error_message.clear();
    QCOMPARE(repository.nodeCount(&error_message), 2);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));

    error_message.clear();
    const QVector<PromptNode> nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    const auto leaked_copy = std::find_if(nodes.cbegin(), nodes.cend(), [](const PromptNode &node) {
        return node.title == QStringLiteral("Root Copy");
    });
    QVERIFY(leaked_copy == nodes.cend());
}


void PromptRepositoryTest::softDeleteRestoreAndPermanentDeleteSubtree()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("trash.sqlite3")), &error_message), qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));

    const auto root = repository.createNode(QString(),
                                            QStringLiteral("Trash Root"),
                                            QStringLiteral("Root body"),
                                            QString(),
                                            QString(),
                                            &error_message);
    QVERIFY2(root.has_value(), qPrintable(error_message));
    const auto child = repository.createNode(root->id,
                                             QStringLiteral("Trash Child"),
                                             QStringLiteral("Child body"),
                                             QString(),
                                             QString(),
                                             &error_message);
    QVERIFY2(child.has_value(), qPrintable(error_message));
    QCOMPARE(repository.subtreeCount(root->id, &error_message), 2);

    QVERIFY2(repository.trashNode(root->id, &error_message), qPrintable(error_message));
    QCOMPARE(repository.nodeCount(&error_message), 0);
    QCOMPARE(repository.trashCount(&error_message), 2);
    QCOMPARE(repository.loadTrashedNodes(&error_message).size(), 2);

    QVERIFY2(repository.restoreNode(root->id, &error_message), qPrintable(error_message));
    QCOMPARE(repository.nodeCount(&error_message), 2);
    QCOMPARE(repository.trashCount(&error_message), 0);

    QVERIFY2(repository.trashNode(root->id, &error_message), qPrintable(error_message));
    QVERIFY2(repository.permanentlyRemoveNode(root->id, &error_message), qPrintable(error_message));
    QCOMPARE(repository.nodeCount(&error_message), 0);
    QCOMPARE(repository.trashCount(&error_message), 0);
}

void PromptRepositoryTest::controllerUndoRedoCreateAndSoftDelete()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("undo.sqlite3")), &error_message), qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));

    PromptGraphModel graph_model;
    PromptController controller(&repository, &graph_model);

    controller.createRootPrompt();
    QCOMPARE(repository.nodeCount(&error_message), 1);
    QVERIFY(controller.canUndo());
    const QString created_id = controller.selectedPromptId();
    QVERIFY(!created_id.isEmpty());

    controller.undo();
    QCOMPARE(repository.nodeCount(&error_message), 0);
    QVERIFY(controller.canRedo());

    controller.redo();
    QCOMPARE(repository.nodeCount(&error_message), 1);
    QCOMPARE(controller.selectedPromptId(), created_id);

    controller.deleteSelectedPrompt();
    QCOMPARE(repository.nodeCount(&error_message), 0);
    QCOMPARE(repository.trashCount(&error_message), 1);

    controller.undo();
    QCOMPARE(repository.nodeCount(&error_message), 1);
    QCOMPARE(repository.trashCount(&error_message), 0);
}

void PromptRepositoryTest::controllerUndoRedoEditMoveDuplicateCopyRestoreAndOverviewPosition()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("undo-coverage.sqlite3")), &error_message), qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));

    PromptGraphModel graph_model;
    PromptController controller(&repository, &graph_model);

    controller.createRootPrompt();
    const QString root_a = controller.selectedPromptId();
    QVERIFY(!root_a.isEmpty());
    controller.saveSelectedPrompt(QStringLiteral("Root A"),
                                  QStringLiteral("Root A body"),
                                  QStringLiteral("Root A description"),
                                  QStringLiteral("alpha,renamed"));

    auto nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    auto root_a_node = findPromptNode(nodes, root_a);
    QVERIFY(root_a_node.has_value());
    QCOMPARE(root_a_node->title, QStringLiteral("Root A"));
    QCOMPARE(root_a_node->tags, QStringLiteral("alpha,renamed"));

    controller.undo();
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    root_a_node = findPromptNode(nodes, root_a);
    QVERIFY(root_a_node.has_value());
    QCOMPARE(root_a_node->title, QStringLiteral("Untitled prompt"));

    controller.redo();
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    root_a_node = findPromptNode(nodes, root_a);
    QVERIFY(root_a_node.has_value());
    QCOMPARE(root_a_node->title, QStringLiteral("Root A"));

    controller.createRootPrompt();
    const QString root_b = controller.selectedPromptId();
    QVERIFY(!root_b.isEmpty());
    controller.saveSelectedPrompt(QStringLiteral("Root B"), QStringLiteral("Root B body"), QString(), QStringLiteral("beta"));

    controller.selectPrompt(root_a);
    controller.createBranchFromSelected();
    const QString child = controller.selectedPromptId();
    QVERIFY(!child.isEmpty());

    controller.moveSelectedPromptUnder(root_b);
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    auto child_node = findPromptNode(nodes, child);
    QVERIFY(child_node.has_value());
    QCOMPARE(child_node->parent_id, root_b);

    controller.undo();
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    child_node = findPromptNode(nodes, child);
    QVERIFY(child_node.has_value());
    QCOMPARE(child_node->parent_id, root_a);

    controller.redo();
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    child_node = findPromptNode(nodes, child);
    QVERIFY(child_node.has_value());
    QCOMPARE(child_node->parent_id, root_b);

    const int count_before_duplicate = repository.nodeCount(&error_message);
    controller.selectPrompt(root_b);
    controller.duplicateSelectedPromptAsSibling();
    QCOMPARE(repository.nodeCount(&error_message), count_before_duplicate + 1);
    const QString duplicate_id = controller.selectedPromptId();
    QVERIFY(!duplicate_id.isEmpty());

    controller.undo();
    QCOMPARE(repository.nodeCount(&error_message), count_before_duplicate);
    controller.redo();
    QCOMPARE(repository.nodeCount(&error_message), count_before_duplicate + 1);

    controller.selectPrompt(root_b);
    const int count_before_invalid_link = repository.nodeCount(&error_message);
    controller.linkSelectedPromptBranchUnder(child);
    QCOMPARE(repository.nodeCount(&error_message), count_before_invalid_link);

    controller.selectPrompt(root_b);
    const int count_before_link = repository.nodeCount(&error_message);
    controller.linkSelectedPromptBranchUnder(root_a);
    QCOMPARE(repository.nodeCount(&error_message), count_before_link + 1); // Reference alias only.
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    const auto linked_alias = findPromptNode(nodes, controller.selectedPromptId());
    QVERIFY(linked_alias.has_value());
    QVERIFY(linked_alias->isLinked());
    QCOMPARE(linked_alias->link_target_id, root_b);
    controller.undo();
    QCOMPARE(repository.nodeCount(&error_message), count_before_link);
    controller.redo();
    QCOMPARE(repository.nodeCount(&error_message), count_before_link + 1);

    controller.selectPrompt(root_b);
    const int count_before_copy = repository.nodeCount(&error_message);
    controller.copySelectedPromptBranchUnder(root_a);
    QCOMPARE(repository.nodeCount(&error_message), count_before_copy + 2); // Explicit deep copy of Root B plus child subtree.
    controller.undo();
    QCOMPARE(repository.nodeCount(&error_message), count_before_copy);
    controller.redo();
    QCOMPARE(repository.nodeCount(&error_message), count_before_copy + 2);

    controller.selectPrompt(root_a);
    controller.movePromptInOverview(root_a, 420, 260);
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    root_a_node = findPromptNode(nodes, root_a);
    QVERIFY(root_a_node.has_value());
    QCOMPARE(root_a_node->map_x, 420);
    QCOMPARE(root_a_node->map_y, 260);
    controller.undo();
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    root_a_node = findPromptNode(nodes, root_a);
    QVERIFY(root_a_node.has_value());
    QCOMPARE(root_a_node->map_x, -1);
    QCOMPARE(root_a_node->map_y, -1);
    controller.redo();
    nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    root_a_node = findPromptNode(nodes, root_a);
    QVERIFY(root_a_node.has_value());
    QCOMPARE(root_a_node->map_x, 420);
    QCOMPARE(root_a_node->map_y, 260);

    controller.deletePrompt(root_a);
    QVERIFY(controller.canUndo());
    QVERIFY(repository.trashCount(&error_message) > 0);
    controller.undo();
    QVERIFY(repository.nodeCount(&error_message) > 0);
    controller.redo();
    QVERIFY(repository.trashCount(&error_message) > 0);

    const QVector<PromptNode> trashed_nodes = repository.loadTrashedNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QVERIFY(!trashed_nodes.isEmpty());
    const QString trashed_id = root_a;
    controller.showTrash();
    controller.selectPrompt(trashed_id);
    controller.restorePrompt(trashed_id);
    QVERIFY(!controller.trashMode());
    QVERIFY(controller.canUndo());

    controller.undo();
    QVERIFY(controller.trashMode());
    QVERIFY(repository.trashCount(&error_message) > 0);

    controller.redo();
    QVERIFY(!controller.trashMode());
    QVERIFY(repository.nodeCount(&error_message) > 0);
}


void PromptRepositoryTest::revisionHistoryCreatesAndRestoresPreviousState()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("revisions.sqlite3")), &error_message), qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));
    QCOMPARE(repository.schemaVersion(&error_message), PromptRepository::targetSchemaVersion());

    const auto prompt = repository.createNode(QString(),
                                              QStringLiteral("Initial Title"),
                                              QStringLiteral("Initial body"),
                                              QStringLiteral("Initial description"),
                                              QStringLiteral("alpha"),
                                              &error_message);
    QVERIFY2(prompt.has_value(), qPrintable(error_message));
    QCOMPARE(repository.loadRevisions(prompt->id, &error_message).size(), 0);

    QVERIFY2(repository.updateNode(prompt->id,
                                   QStringLiteral("Second Title"),
                                   QStringLiteral("Second body"),
                                   QStringLiteral("Second description"),
                                   QStringLiteral("beta"),
                                   &error_message),
             qPrintable(error_message));

    QVector<PromptRevision> revisions = repository.loadRevisions(prompt->id, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(revisions.size(), 1);
    QCOMPARE(revisions.first().title, QStringLiteral("Initial Title"));
    QCOMPARE(revisions.first().body, QStringLiteral("Initial body"));
    QCOMPARE(revisions.first().description, QStringLiteral("Initial description"));
    QCOMPARE(revisions.first().tags, QStringLiteral("alpha"));

    const QString initial_revision_id = revisions.first().id;

    QVERIFY2(repository.updateNode(prompt->id,
                                   QStringLiteral("Third Title"),
                                   QStringLiteral("Third body"),
                                   QStringLiteral("Third description"),
                                   QStringLiteral("gamma"),
                                   &error_message),
             qPrintable(error_message));
    QCOMPARE(repository.loadRevisions(prompt->id, &error_message).size(), 2);

    QVERIFY2(repository.restoreRevision(initial_revision_id, &error_message), qPrintable(error_message));

    const QVector<PromptNode> nodes = repository.loadNodes(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    const auto restored = findPromptNode(nodes, prompt->id);
    QVERIFY(restored.has_value());
    QCOMPARE(restored->title, QStringLiteral("Initial Title"));
    QCOMPARE(restored->body, QStringLiteral("Initial body"));
    QCOMPARE(restored->description, QStringLiteral("Initial description"));
    QCOMPARE(restored->tags, QStringLiteral("alpha"));

    revisions = repository.loadRevisions(prompt->id, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QVERIFY(revisions.size() >= 3);
    const auto third_state_revision = std::find_if(revisions.cbegin(), revisions.cend(), [](const PromptRevision &revision) {
        return revision.title == QStringLiteral("Third Title") && revision.body == QStringLiteral("Third body");
    });
    QVERIFY(third_state_revision != revisions.cend());
}


void PromptRepositoryTest::fullTextSearchFindsFieldsAndStaysSynchronizedWhenAvailable()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("fts.sqlite3")), &error_message), qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));

    if (!repository.isFullTextSearchAvailable(&error_message)) {
        QSKIP("SQLite FTS5 is not available in this Qt SQLite build.");
    }

    const auto root = repository.createNode(QString(),
                                            QStringLiteral("Launch Checklist"),
                                            QStringLiteral("Prepare the orbital transfer window."),
                                            QStringLiteral("Mission operations template"),
                                            QStringLiteral("flight,operations"),
                                            &error_message);
    QVERIFY2(root.has_value(), qPrintable(error_message));

    const auto sibling = repository.createNode(QString(),
                                               QStringLiteral("Recipe Notes"),
                                               QStringLiteral("Bake bread slowly."),
                                               QStringLiteral("Kitchen scratchpad"),
                                               QStringLiteral("food"),
                                               &error_message);
    QVERIFY2(sibling.has_value(), qPrintable(error_message));

    auto ids = repository.searchPromptIds(QStringLiteral("orbital"), PromptRepository::SearchBackend::Fts5, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(ids, QStringList{root->id});

    ids = repository.searchPromptIds(QStringLiteral("Mission"), PromptRepository::SearchBackend::Fts5, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(ids, QStringList{root->id});

    ids = repository.searchPromptIds(QStringLiteral("operations"), PromptRepository::SearchBackend::Fts5, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(ids, QStringList{root->id});

    QVERIFY2(repository.updateNode(root->id,
                                   QStringLiteral("Launch Checklist"),
                                   QStringLiteral("Verify heliotrope guidance constraints."),
                                   QStringLiteral("Mission operations template"),
                                   QStringLiteral("flight,operations"),
                                   &error_message),
             qPrintable(error_message));

    ids = repository.searchPromptIds(QStringLiteral("orbital"), PromptRepository::SearchBackend::Fts5, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QVERIFY(ids.isEmpty());

    ids = repository.searchPromptIds(QStringLiteral("heliotrope"), PromptRepository::SearchBackend::Fts5, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(ids, QStringList{root->id});

    QVERIFY2(repository.trashNode(root->id, &error_message), qPrintable(error_message));
    ids = repository.searchPromptIds(QStringLiteral("heliotrope"), PromptRepository::SearchBackend::Fts5, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QVERIFY(ids.isEmpty());

    QVERIFY2(repository.restoreNode(root->id, &error_message), qPrintable(error_message));
    ids = repository.searchPromptIds(QStringLiteral("heliotrope"), PromptRepository::SearchBackend::Fts5, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(ids, QStringList{root->id});

    QVERIFY2(repository.permanentlyRemoveNode(root->id, &error_message), qPrintable(error_message));
    ids = repository.searchPromptIds(QStringLiteral("heliotrope"), PromptRepository::SearchBackend::Fts5, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QVERIFY(ids.isEmpty());
}

void PromptRepositoryTest::fallbackSearchFindsFieldsAndExcludesTrashedPrompts()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("fallback.sqlite3")), &error_message), qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));

    const auto root = repository.createNode(QString(),
                                            QStringLiteral("Safety Review"),
                                            QStringLiteral("Check allocator ownership and shutdown paths."),
                                            QStringLiteral("Concurrency checklist"),
                                            QStringLiteral("cpp,safety"),
                                            &error_message);
    QVERIFY2(root.has_value(), qPrintable(error_message));

    const auto other = repository.createNode(QString(),
                                             QStringLiteral("Meeting Notes"),
                                             QStringLiteral("Discuss roadmap."),
                                             QStringLiteral("General planning"),
                                             QStringLiteral("planning"),
                                             &error_message);
    QVERIFY2(other.has_value(), qPrintable(error_message));

    auto ids = repository.searchPromptIds(QStringLiteral("allocator"), PromptRepository::SearchBackend::Fallback, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(ids, QStringList{root->id});

    ids = repository.searchPromptIds(QStringLiteral("Concurrency"), PromptRepository::SearchBackend::Fallback, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(ids, QStringList{root->id});

    ids = repository.searchPromptIds(QStringLiteral("#safety allocator"), PromptRepository::SearchBackend::Fallback, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(ids, QStringList{root->id});

    QVERIFY2(repository.trashNode(root->id, &error_message), qPrintable(error_message));
    ids = repository.searchPromptIds(QStringLiteral("allocator"), PromptRepository::SearchBackend::Fallback, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QVERIFY(ids.isEmpty());
}

void PromptRepositoryTest::usageAnalyticsRecordsAndAggregates()
{
    QTemporaryDir temporary_dir;
    QVERIFY(temporary_dir.isValid());

    QString error_message;
    PromptRepository repository;
    QVERIFY2(repository.open(temporary_dir.filePath(QStringLiteral("usage.sqlite3")), &error_message), qPrintable(error_message));
    QVERIFY2(repository.initializeSchema(&error_message), qPrintable(error_message));

    const auto root = repository.createNode(QString(),
                                            QStringLiteral("Root"),
                                            QStringLiteral("Root body content"),
                                            QString(),
                                            QStringLiteral("root"),
                                            &error_message);
    QVERIFY2(root.has_value(), qPrintable(error_message));
    const auto child = repository.createNode(root->id,
                                             QStringLiteral("Child"),
                                             QStringLiteral("Child body content"),
                                             QString(),
                                             QStringLiteral("child"),
                                             &error_message);
    QVERIFY2(child.has_value(), qPrintable(error_message));

    QVERIFY2(repository.recordPromptUsageEvent(root->id, QStringLiteral("copy"), 100, 25, &error_message), qPrintable(error_message));
    QVERIFY2(repository.recordPromptUsageEvent(root->id, QStringLiteral("copy"), 80, 20, &error_message), qPrintable(error_message));
    QVERIFY2(repository.recordPromptUsageEvent(child->id, QStringLiteral("copy_chain"), 40, 10, &error_message), qPrintable(error_message));

    const QVariantMap global = repository.loadGlobalUsageStats(&error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QCOMPARE(global.value(QStringLiteral("eventCount")).toInt(), 3);
    QCOMPARE(global.value(QStringLiteral("copiedCharacters")).toInt(), 220);
    QCOMPARE(global.value(QStringLiteral("copiedEstimatedTokens")).toInt(), 55);

    const QVariantList popular = repository.loadPopularPromptStats(5, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QVERIFY(popular.size() >= 2);
    QCOMPARE(popular.first().toMap().value(QStringLiteral("id")).toString(), root->id);
    QCOMPARE(popular.first().toMap().value(QStringLiteral("uses")).toInt(), 2);

    const QVariantList weekly = repository.loadUsageTimelineStats(QStringLiteral("week"), 8, &error_message);
    QVERIFY2(error_message.isEmpty(), qPrintable(error_message));
    QVERIFY(!weekly.isEmpty());
    QVERIFY(weekly.first().toMap().value(QStringLiteral("bucket")).toString().startsWith(QStringLiteral("20")));
}

QTEST_MAIN(PromptRepositoryTest)
#include "test_promptrepository.moc"
