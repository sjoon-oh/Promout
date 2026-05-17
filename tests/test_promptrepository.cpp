#include <QTemporaryDir>

#include <algorithm>
#include <QtTest/QTest>

#include "prompt/promptrepository.h"

class PromptRepositoryTest final : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void createsUpdatesAndDeletesPromptTree();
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
}

QTEST_MAIN(PromptRepositoryTest)
#include "test_promptrepository.moc"
