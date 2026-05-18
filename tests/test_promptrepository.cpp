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
    void freshDatabaseInitializesMigrationMetadata();
    void migratesLegacyDatabaseAndCreatesBackup();
    void rejectsFutureSchemaVersion();
    void markdownWorkspaceRoundTripPreservesHierarchyAndMetadata();
    void subtreeCopyRollsBackPartialInsertOnFailure();
    void softDeleteRestoreAndPermanentDeleteSubtree();
    void controllerUndoRedoCreateAndSoftDelete();
    void controllerUndoRedoEditMoveDuplicateCopyRestoreAndOverviewPosition();
    void revisionHistoryCreatesAndRestoresPreviousState();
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

    const QStringList backup_files = QDir(temporary_dir.path()).entryList(
        QStringList{QStringLiteral("legacy.sqlite3.migration-v0-to-v%1-*.bak").arg(PromptRepository::targetSchemaVersion())},
        QDir::Files);
    QCOMPARE(backup_files.size(), 1);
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
    const int count_before_copy = repository.nodeCount(&error_message);
    controller.linkSelectedPromptBranchUnder(root_a);
    QCOMPARE(repository.nodeCount(&error_message), count_before_copy + 2); // Root B plus its child subtree copy.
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

QTEST_MAIN(PromptRepositoryTest)
#include "test_promptrepository.moc"
