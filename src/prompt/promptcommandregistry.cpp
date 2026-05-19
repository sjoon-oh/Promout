#include "prompt/promptcommandregistry.h"

#include <QVariantMap>

namespace
{
QVector<PromptCommandDefinition> buildCommands()
{
    return {
        {QStringLiteral("prompt.createRoot"),
         QStringLiteral("Create Root Prompt"),
         QStringLiteral("Create"),
         QStringLiteral("new root prompt create"),
         false,
         true},
        {QStringLiteral("prompt.createChild"),
         QStringLiteral("Create Child Prompt"),
         QStringLiteral("Create"),
         QStringLiteral("new child branch prompt create"),
         true,
         true},
        {QStringLiteral("prompt.rename"),
         QStringLiteral("Rename Prompt"),
         QStringLiteral("Edit"),
         QStringLiteral("rename edit title prompt"),
         true,
         true},
        {QStringLiteral("prompt.move"),
         QStringLiteral("Move Prompt…"),
         QStringLiteral("Organize"),
         QStringLiteral("move reparent parent prompt"),
         true,
         true},
        {QStringLiteral("prompt.moveToRoot"),
         QStringLiteral("Move Prompt to Root"),
         QStringLiteral("Organize"),
         QStringLiteral("move root reparent prompt"),
         true,
         true},
        {QStringLiteral("prompt.link"),
         QStringLiteral("Link Prompt Here…"),
         QStringLiteral("Organize"),
         QStringLiteral("link alias reference prompt original"),
         true,
         true},
        {QStringLiteral("prompt.copyBranch"),
         QStringLiteral("Copy Branch Here…"),
         QStringLiteral("Organize"),
         QStringLiteral("deep copy duplicate branch subtree"),
         true,
         true},
        {QStringLiteral("prompt.copy"),
         QStringLiteral("Copy Prompt Body"),
         QStringLiteral("Copy"),
         QStringLiteral("copy prompt body clipboard"),
         true,
         false},
        {QStringLiteral("prompt.copyRendered"),
         QStringLiteral("Copy Rendered Prompt Chain"),
         QStringLiteral("Copy"),
         QStringLiteral("copy rendered chain ancestors clipboard"),
         true,
         false},
        {QStringLiteral("prompt.copyMarkdown"),
         QStringLiteral("Copy Prompt as Markdown"),
         QStringLiteral("Copy"),
         QStringLiteral("copy markdown prompt clipboard"),
         true,
         false},
        {QStringLiteral("prompt.copyPath"),
         QStringLiteral("Copy Prompt Path"),
         QStringLiteral("Copy"),
         QStringLiteral("copy path title tag location clipboard"),
         true,
         false},
        {QStringLiteral("export.promptText"),
         QStringLiteral("Export Prompt as Text…"),
         QStringLiteral("Export"),
         QStringLiteral("export prompt text txt file"),
         true,
         false},
        {QStringLiteral("export.promptMarkdown"),
         QStringLiteral("Export Prompt as Markdown…"),
         QStringLiteral("Export"),
         QStringLiteral("export prompt markdown md file"),
         true,
         false},
        {QStringLiteral("export.subtreeMarkdown"),
         QStringLiteral("Export Subtree as Markdown Folder…"),
         QStringLiteral("Export"),
         QStringLiteral("export subtree markdown folder workspace"),
         true,
         false},
        {QStringLiteral("export.libraryMarkdown"),
         QStringLiteral("Export Library as Markdown Folder…"),
         QStringLiteral("Export"),
         QStringLiteral("export library markdown folder workspace all"),
         false,
         false},
        {QStringLiteral("export.database"),
         QStringLiteral("Export Database…"),
         QStringLiteral("Export"),
         QStringLiteral("export database sqlite backup"),
         false,
         false},
        {QStringLiteral("import.markdownMerge"),
         QStringLiteral("Import Markdown Folder…"),
         QStringLiteral("Import"),
         QStringLiteral("import markdown folder workspace merge"),
         false,
         true},
        {QStringLiteral("import.markdownUnderSelected"),
         QStringLiteral("Import Markdown Folder Under Selected…"),
         QStringLiteral("Import"),
         QStringLiteral("import markdown folder workspace selected child"),
         true,
         true},
        {QStringLiteral("import.database"),
         QStringLiteral("Import Database…"),
         QStringLiteral("Import"),
         QStringLiteral("import database sqlite replace"),
         false,
         false},
        {QStringLiteral("view.settings"),
         QStringLiteral("Open Settings"),
         QStringLiteral("View"),
         QStringLiteral("settings preferences options"),
         false,
         false},
        {QStringLiteral("view.trash"),
         QStringLiteral("Open Trash"),
         QStringLiteral("View"),
         QStringLiteral("trash deleted prompts"),
         false,
         false},
        {QStringLiteral("view.library"),
         QStringLiteral("Open Library"),
         QStringLiteral("View"),
         QStringLiteral("library prompts"),
         false,
         false},
    };
}
} // namespace

QVector<PromptCommandDefinition> PromptCommandRegistry::commands()
{
    static const QVector<PromptCommandDefinition> registered_commands = buildCommands();
    return registered_commands;
}

QVariantList PromptCommandRegistry::toVariantList(bool has_selection, bool trash_mode)
{
    QVariantList items;
    const QVector<PromptCommandDefinition> registered_commands = commands();
    items.reserve(registered_commands.size());
    for (const PromptCommandDefinition &command : registered_commands) {
        const bool enabled = (!command.requires_selection || has_selection)
            && (!command.disabled_in_trash || !trash_mode);
        QVariantMap item;
        item.insert(QStringLiteral("id"), command.id);
        item.insert(QStringLiteral("title"), command.title);
        item.insert(QStringLiteral("category"), command.category);
        item.insert(QStringLiteral("keywords"), command.keywords);
        item.insert(QStringLiteral("requiresSelection"), command.requires_selection);
        item.insert(QStringLiteral("disabledInTrash"), command.disabled_in_trash);
        item.insert(QStringLiteral("enabled"), enabled);
        items.push_back(item);
    }
    return items;
}
