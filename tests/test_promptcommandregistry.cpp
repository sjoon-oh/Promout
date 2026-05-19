#include "prompt/promptcommandregistry.h"

#include <QtTest/QtTest>

#include <QSet>
#include <QVariantMap>

class PromptCommandRegistryTest final : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void commandsHaveUniqueStableIds();
    void requiredCommandPaletteActionsAreRegistered();
    void contextFlagsDisableUnavailableCommands();
};

void PromptCommandRegistryTest::commandsHaveUniqueStableIds()
{
    const QVector<PromptCommandDefinition> commands = PromptCommandRegistry::commands();
    QVERIFY(!commands.isEmpty());

    QSet<QString> ids;
    for (const PromptCommandDefinition &command : commands) {
        QVERIFY2(!command.id.trimmed().isEmpty(), "Command id must not be empty.");
        QVERIFY2(!command.title.trimmed().isEmpty(), qPrintable(QStringLiteral("Command %1 must have a title.").arg(command.id)));
        QVERIFY2(!command.category.trimmed().isEmpty(), qPrintable(QStringLiteral("Command %1 must have a category.").arg(command.id)));
        QVERIFY2(!ids.contains(command.id), qPrintable(QStringLiteral("Duplicate command id: %1").arg(command.id)));
        ids.insert(command.id);
    }
}

void PromptCommandRegistryTest::requiredCommandPaletteActionsAreRegistered()
{
    QSet<QString> ids;
    const QVector<PromptCommandDefinition> commands = PromptCommandRegistry::commands();
    for (const PromptCommandDefinition &command : commands) {
        ids.insert(command.id);
    }

    const QStringList required_ids = {
        QStringLiteral("prompt.createRoot"),
        QStringLiteral("prompt.createChild"),
        QStringLiteral("prompt.rename"),
        QStringLiteral("prompt.move"),
        QStringLiteral("prompt.moveToRoot"),
        QStringLiteral("prompt.link"),
        QStringLiteral("prompt.copyBranch"),
        QStringLiteral("prompt.copy"),
        QStringLiteral("prompt.copyRendered"),
        QStringLiteral("export.promptText"),
        QStringLiteral("export.promptMarkdown"),
        QStringLiteral("export.subtreeMarkdown"),
        QStringLiteral("export.libraryMarkdown"),
        QStringLiteral("import.markdownMerge"),
        QStringLiteral("view.settings"),
        QStringLiteral("view.trash")
    };

    for (const QString &id : required_ids) {
        QVERIFY2(ids.contains(id), qPrintable(QStringLiteral("Missing command id: %1").arg(id)));
    }
}

void PromptCommandRegistryTest::contextFlagsDisableUnavailableCommands()
{
    const QVariantList no_selection_library = PromptCommandRegistry::toVariantList(false, false);
    const QVariantList selected_trash = PromptCommandRegistry::toVariantList(true, true);

    auto enabledFor = [](const QVariantList &items, const QString &id) {
        for (const QVariant &item_variant : items) {
            const QVariantMap item = item_variant.toMap();
            if (item.value(QStringLiteral("id")).toString() == id) {
                return item.value(QStringLiteral("enabled")).toBool();
            }
        }
        return false;
    };

    QVERIFY(!enabledFor(no_selection_library, QStringLiteral("prompt.createChild")));
    QVERIFY(!enabledFor(no_selection_library, QStringLiteral("prompt.rename")));
    QVERIFY(!enabledFor(no_selection_library, QStringLiteral("prompt.link")));
    QVERIFY(!enabledFor(no_selection_library, QStringLiteral("prompt.copyBranch")));
    QVERIFY(enabledFor(no_selection_library, QStringLiteral("prompt.createRoot")));
    QVERIFY(!enabledFor(selected_trash, QStringLiteral("prompt.createRoot")));
    QVERIFY(!enabledFor(selected_trash, QStringLiteral("prompt.createChild")));
    QVERIFY(!enabledFor(selected_trash, QStringLiteral("prompt.link")));
    QVERIFY(!enabledFor(selected_trash, QStringLiteral("prompt.copyBranch")));
    QVERIFY(enabledFor(selected_trash, QStringLiteral("prompt.copy")));
}

QTEST_MAIN(PromptCommandRegistryTest)
#include "test_promptcommandregistry.moc"
