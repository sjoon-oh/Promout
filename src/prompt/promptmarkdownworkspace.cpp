#include "prompt/promptmarkdownworkspace.h"

#include "prompt/promptrepository.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStringConverter>
#include <QTextStream>
#include <QUuid>

#include <algorithm>

namespace
{
struct ParsedMarkdownPrompt
{
    QString id;
    QString parent_id;
    QString title;
    QString body;
    QString description;
    QString tags;
    int sort_order = -1;
    int map_x = -1;
    int map_y = -1;
    QString created_at;
    QString updated_at;
    QString absolute_file_path;
    QString relative_file_path;
    QString directory_key;
    QString source_parent_id;
    int depth = 0;
};

void setError(QString *error_message, const QString &message)
{
    if (error_message != nullptr) {
        *error_message = message;
    }
}

QString nowUtcIso()
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}

QString yamlQuote(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    escaped.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    escaped.replace(QLatin1Char('\r'), QStringLiteral(""));
    return QStringLiteral("\"%1\"").arg(escaped);
}

QString unquoteYamlScalar(QString value)
{
    value = value.trimmed();
    if (value.size() >= 2 && value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"'))) {
        value = value.mid(1, value.size() - 2);
        QString out;
        out.reserve(value.size());
        for (qsizetype i = 0; i < value.size(); ++i) {
            if (value.at(i) == QLatin1Char('\\') && i + 1 < value.size()) {
                const QChar next = value.at(++i);
                if (next == QLatin1Char('n')) {
                    out.append(QLatin1Char('\n'));
                } else if (next == QLatin1Char('r')) {
                    out.append(QLatin1Char('\r'));
                } else {
                    out.append(next);
                }
            } else {
                out.append(value.at(i));
            }
        }
        return out;
    }
    if (value == QStringLiteral("null") || value == QStringLiteral("~")) {
        return QString();
    }
    return value;
}

QStringList parseTagsFromScalar(QString value)
{
    value = value.trimmed();
    if (value.startsWith(QLatin1Char('[')) && value.endsWith(QLatin1Char(']'))) {
        value = value.mid(1, value.size() - 2);
    }

    QStringList tags;
    const QStringList parts = value.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (QString tag : parts) {
        tag = unquoteYamlScalar(tag).trimmed();
        if (!tag.isEmpty()) {
            tags.push_back(tag);
        }
    }
    tags.removeDuplicates();
    return tags;
}

QString normalizeTags(const QStringList &tags)
{
    QStringList normalized;
    for (QString tag : tags) {
        tag = tag.trimmed();
        if (!tag.isEmpty()) {
            normalized.push_back(tag);
        }
    }
    normalized.removeDuplicates();
    normalized.sort(Qt::CaseInsensitive);
    return normalized.join(QStringLiteral(","));
}

QStringList tagsFromString(const QString &tags)
{
    QStringList out;
    for (QString tag : tags.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        tag = tag.trimmed();
        if (!tag.isEmpty()) {
            out.push_back(tag);
        }
    }
    out.removeDuplicates();
    out.sort(Qt::CaseInsensitive);
    return out;
}

QString sanitizeFilePart(QString value)
{
    value = value.trimmed().toLower();
    value.replace(QRegularExpression(QStringLiteral("[^a-z0-9._ -]+")), QStringLiteral("-"));
    value.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral("-"));
    value.replace(QRegularExpression(QStringLiteral("-+")), QStringLiteral("-"));
    value = value.trimmed();
    while (value.startsWith(QLatin1Char('-')) || value.startsWith(QLatin1Char('.'))) {
        value.remove(0, 1);
    }
    while (value.endsWith(QLatin1Char('-')) || value.endsWith(QLatin1Char('.'))) {
        value.chop(1);
    }
    if (value.isEmpty()) {
        value = QStringLiteral("untitled-prompt");
    }
    if (value.size() > 64) {
        value = value.left(64);
        while (value.endsWith(QLatin1Char('-')) || value.endsWith(QLatin1Char('.'))) {
            value.chop(1);
        }
    }
    return value;
}

QString stableNodeDirectoryName(const PromptNode &node, int sibling_index)
{
    const QString index = QStringLiteral("%1").arg(std::max(0, sibling_index), 3, 10, QLatin1Char('0'));
    const QString title = sanitizeFilePart(node.title);
    const QString suffix = node.id.left(8).isEmpty() ? QStringLiteral("noid") : node.id.left(8);
    return QStringLiteral("%1-%2--%3").arg(index, title, suffix);
}

QString frontmatterForNode(const PromptNode &node)
{
    QStringList lines;
    lines << QStringLiteral("---");
    lines << QStringLiteral("id: %1").arg(yamlQuote(node.id));
    lines << QStringLiteral("title: %1").arg(yamlQuote(node.title));
    lines << QStringLiteral("parent_id: %1").arg(node.parent_id.isEmpty() ? QStringLiteral("null") : yamlQuote(node.parent_id));
    lines << QStringLiteral("description: %1").arg(yamlQuote(node.description));
    const QStringList tags = tagsFromString(node.tags);
    if (tags.isEmpty()) {
        lines << QStringLiteral("tags: []");
    } else {
        lines << QStringLiteral("tags:");
        for (const QString &tag : tags) {
            lines << QStringLiteral("  - %1").arg(yamlQuote(tag));
        }
    }
    lines << QStringLiteral("created_at: %1").arg(yamlQuote(node.created_at));
    lines << QStringLiteral("updated_at: %1").arg(yamlQuote(node.updated_at));
    lines << QStringLiteral("sort_order: %1").arg(node.sort_order);
    if (node.map_x >= 0) {
        lines << QStringLiteral("map_x: %1").arg(node.map_x);
    }
    if (node.map_y >= 0) {
        lines << QStringLiteral("map_y: %1").arg(node.map_y);
    }
    lines << QStringLiteral("---");
    return lines.join(QStringLiteral("\n"));
}

bool writeTextFile(const QString &file_path, const QString &text, QString *error_message)
{
    const QFileInfo file_info(file_path);
    const QDir parent_dir = file_info.absoluteDir();
    if (!parent_dir.exists() && !QDir().mkpath(parent_dir.absolutePath())) {
        setError(error_message, QStringLiteral("Could not create directory: %1").arg(parent_dir.absolutePath()));
        return false;
    }

    QFile file(file_path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        setError(error_message, QStringLiteral("Could not open %1: %2").arg(file_path, file.errorString()));
        return false;
    }
    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    stream << text;
    if (!text.endsWith(QLatin1Char('\n'))) {
        stream << Qt::endl;
    }
    stream.flush();
    if (file.error() != QFileDevice::NoError) {
        setError(error_message, QStringLiteral("Could not write %1: %2").arg(file_path, file.errorString()));
        return false;
    }
    return true;
}


PromptNode materializedExportNode(const PromptNode &node)
{
    PromptNode export_node = node;
    if (node.isLinked() && !node.hasBrokenLink()) {
        export_node.body = node.effectiveBody();
        export_node.description = node.effectiveDescription();
        export_node.tags = node.effectiveTags();
    }
    return export_node;
}

QHash<QString, QVector<PromptNode>> childrenByParent(const QVector<PromptNode> &nodes)
{
    QHash<QString, QVector<PromptNode>> children;
    for (const PromptNode &node : nodes) {
        children[node.parent_id].push_back(node);
    }
    for (auto it = children.begin(); it != children.end(); ++it) {
        std::sort(it.value().begin(), it.value().end(), [](const PromptNode &left, const PromptNode &right) {
            if (left.sort_order != right.sort_order) {
                return left.sort_order < right.sort_order;
            }
            return QString::localeAwareCompare(left.title, right.title) < 0;
        });
    }
    return children;
}

bool exportNodeDirectory(const PromptNode &node,
                         const QHash<QString, QVector<PromptNode>> &children,
                         const QString &directory_path,
                         QString *error_message)
{
    QDir dir;
    if (!dir.mkpath(directory_path)) {
        setError(error_message, QStringLiteral("Could not create export directory: %1").arg(directory_path));
        return false;
    }

    const PromptNode export_node = materializedExportNode(node);
    const QString markdown = frontmatterForNode(export_node) + QStringLiteral("\n") + export_node.body;
    if (!writeTextFile(QDir(directory_path).filePath(QStringLiteral("prompt.md")), markdown, error_message)) {
        return false;
    }

    const QVector<PromptNode> child_nodes = children.value(node.id);
    for (int i = 0; i < child_nodes.size(); ++i) {
        const PromptNode &child = child_nodes.at(i);
        const QString child_dir = QDir(directory_path).filePath(stableNodeDirectoryName(child, i));
        if (!exportNodeDirectory(child, children, child_dir, error_message)) {
            return false;
        }
    }
    return true;
}

bool readTextFile(const QString &file_path, QString *text, QString *error_message)
{
    QFile file(file_path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setError(error_message, QStringLiteral("Could not open %1: %2").arg(file_path, file.errorString()));
        return false;
    }
    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    *text = stream.readAll();
    if (file.error() != QFileDevice::NoError) {
        setError(error_message, QStringLiteral("Could not read %1: %2").arg(file_path, file.errorString()));
        return false;
    }
    return true;
}

bool splitFrontmatter(const QString &text, QString *frontmatter, QString *body)
{
    QString normalized = text;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    if (!normalized.startsWith(QStringLiteral("---\n"))) {
        *frontmatter = QString();
        *body = normalized;
        return true;
    }
    const int closing = normalized.indexOf(QStringLiteral("\n---\n"), 4);
    if (closing < 0) {
        return false;
    }
    *frontmatter = normalized.mid(4, closing - 4);
    *body = normalized.mid(closing + 5);
    return true;
}

QHash<QString, QString> parseYamlScalars(const QStringList &lines, QStringList *tags)
{
    QHash<QString, QString> fields;
    tags->clear();
    QString active_list_key;

    for (QString line : lines) {
        if (line.trimmed().isEmpty() || line.trimmed().startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (!active_list_key.isEmpty() && line.startsWith(QStringLiteral("  -"))) {
            QString item = line.mid(line.indexOf(QLatin1Char('-')) + 1).trimmed();
            if (active_list_key == QStringLiteral("tags")) {
                tags->push_back(unquoteYamlScalar(item));
            }
            continue;
        }
        if (!active_list_key.isEmpty() && line.trimmed() == QStringLiteral("[]")) {
            continue;
        }
        active_list_key.clear();

        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon <= 0) {
            continue;
        }
        const QString key = line.left(colon).trimmed();
        const QString value = line.mid(colon + 1).trimmed();
        if (key == QStringLiteral("tags")) {
            if (value.isEmpty()) {
                active_list_key = key;
            } else {
                *tags = parseTagsFromScalar(value);
            }
        } else {
            fields.insert(key, unquoteYamlScalar(value));
        }
    }
    tags->removeDuplicates();
    return fields;
}

ParsedMarkdownPrompt parseMarkdownPrompt(const QString &file_path, const QString &workspace_root, QString *error_message)
{
    QString text;
    if (!readTextFile(file_path, &text, error_message)) {
        ParsedMarkdownPrompt failed;
        failed.absolute_file_path = file_path;
        return failed;
    }

    QString frontmatter;
    QString body;
    if (!splitFrontmatter(text, &frontmatter, &body)) {
        setError(error_message, QStringLiteral("Invalid YAML frontmatter delimiter in %1").arg(file_path));
        ParsedMarkdownPrompt failed;
        failed.absolute_file_path = file_path;
        return failed;
    }

    QStringList tags;
    const QHash<QString, QString> fields = parseYamlScalars(frontmatter.split(QLatin1Char('\n')), &tags);
    const QFileInfo file_info(file_path);
    const QDir root_dir(workspace_root);

    ParsedMarkdownPrompt prompt;
    prompt.absolute_file_path = file_info.absoluteFilePath();
    prompt.relative_file_path = root_dir.relativeFilePath(file_info.absoluteFilePath());
    prompt.directory_key = root_dir.relativeFilePath(file_info.absoluteDir().absolutePath());
    prompt.depth = prompt.relative_file_path.count(QLatin1Char('/'));
    prompt.id = fields.value(QStringLiteral("id")).trimmed();
    prompt.parent_id = fields.value(QStringLiteral("parent_id"), fields.value(QStringLiteral("parent"))).trimmed();
    prompt.title = fields.value(QStringLiteral("title")).trimmed();
    if (prompt.title.isEmpty()) {
        prompt.title = file_info.completeBaseName();
        if (prompt.title == QStringLiteral("prompt")) {
            prompt.title = QFileInfo(file_info.absoluteDir().absolutePath()).baseName();
        }
    }
    prompt.body = body;
    prompt.description = fields.value(QStringLiteral("description"));
    prompt.tags = normalizeTags(tags);
    bool ok = false;
    prompt.sort_order = fields.value(QStringLiteral("sort_order")).toInt(&ok);
    if (!ok) {
        prompt.sort_order = -1;
    }
    prompt.map_x = fields.value(QStringLiteral("map_x")).toInt(&ok);
    if (!ok) {
        prompt.map_x = -1;
    }
    prompt.map_y = fields.value(QStringLiteral("map_y")).toInt(&ok);
    if (!ok) {
        prompt.map_y = -1;
    }
    prompt.created_at = fields.value(QStringLiteral("created_at"));
    prompt.updated_at = fields.value(QStringLiteral("updated_at"));
    return prompt;
}

QString uniqueTitleForParent(const QString &title,
                             const QString &parent_id,
                             const QHash<QString, QSet<QString>> &titles_by_parent,
                             bool *renamed)
{
    const QString base = title.trimmed().isEmpty() ? QStringLiteral("Untitled prompt") : title.trimmed();
    QSet<QString> titles = titles_by_parent.value(parent_id);
    if (!titles.contains(base.toCaseFolded())) {
        if (renamed != nullptr) {
            *renamed = false;
        }
        return base;
    }

    for (int suffix = 1; suffix < 10000; ++suffix) {
        const QString candidate = QStringLiteral("%1 (Imported%2)")
                                      .arg(base, suffix == 1 ? QString() : QStringLiteral(" %1").arg(suffix));
        if (!titles.contains(candidate.toCaseFolded())) {
            if (renamed != nullptr) {
                *renamed = true;
            }
            return candidate;
        }
    }

    if (renamed != nullptr) {
        *renamed = true;
    }
    return QStringLiteral("%1 (%2)").arg(base, QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
}

QString generatedImportId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}
} // namespace

bool PromptMarkdownWorkspace::exportPromptToFile(const PromptNode &node, const QString &file_path, QString *error_message)
{
    const PromptNode export_node = materializedExportNode(node);
    const QString markdown = frontmatterForNode(export_node) + QStringLiteral("\n") + export_node.body;
    return writeTextFile(file_path, markdown, error_message);
}

bool PromptMarkdownWorkspace::exportLibraryToFolder(const QVector<PromptNode> &nodes, const QString &folder_path, QString *error_message)
{
    QDir dir;
    if (!dir.mkpath(folder_path)) {
        setError(error_message, QStringLiteral("Could not create export folder: %1").arg(folder_path));
        return false;
    }

    const QHash<QString, QVector<PromptNode>> children = childrenByParent(nodes);
    const QVector<PromptNode> roots = children.value(QString());
    for (int i = 0; i < roots.size(); ++i) {
        const PromptNode &root = roots.at(i);
        const QString root_dir = QDir(folder_path).filePath(stableNodeDirectoryName(root, i));
        if (!exportNodeDirectory(root, children, root_dir, error_message)) {
            return false;
        }
    }
    return true;
}

bool PromptMarkdownWorkspace::exportSubtreeToFolder(const QVector<PromptNode> &nodes,
                                                    const QString &root_id,
                                                    const QString &folder_path,
                                                    QString *error_message)
{
    const auto root_it = std::find_if(nodes.cbegin(), nodes.cend(), [&](const PromptNode &node) {
        return node.id == root_id;
    });
    if (root_it == nodes.cend()) {
        setError(error_message, QStringLiteral("Selected prompt does not exist."));
        return false;
    }

    QDir dir;
    if (!dir.mkpath(folder_path)) {
        setError(error_message, QStringLiteral("Could not create export folder: %1").arg(folder_path));
        return false;
    }

    const QHash<QString, QVector<PromptNode>> children = childrenByParent(nodes);
    const QString root_dir = QDir(folder_path).filePath(stableNodeDirectoryName(*root_it, root_it->sort_order));
    return exportNodeDirectory(*root_it, children, root_dir, error_message);
}

PromptMarkdownWorkspace::ImportResult PromptMarkdownWorkspace::importFolder(const QString &folder_path,
                                                                            PromptRepository &repository,
                                                                            ImportMode mode,
                                                                            const QString &parent_id,
                                                                            QString *error_message)
{
    ImportResult result;
    const QFileInfo folder_info(folder_path);
    if (!folder_info.exists() || !folder_info.isDir()) {
        setError(error_message, QStringLiteral("Markdown import folder does not exist: %1").arg(folder_path));
        result.errors = 1;
        return result;
    }

    QVector<ParsedMarkdownPrompt> parsed_prompts;
    QSet<QString> relative_paths;
    QHash<QString, QString> directory_to_id;
    QDirIterator iterator(folder_info.absoluteFilePath(), QStringList{QStringLiteral("*.md"), QStringLiteral("*.markdown")}, QDir::Files, QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString file_path = iterator.next();
        QString parse_error;
        ParsedMarkdownPrompt parsed = parseMarkdownPrompt(file_path, folder_info.absoluteFilePath(), &parse_error);
        if (!parse_error.isEmpty()) {
            result.errors += 1;
            result.messages << parse_error;
            continue;
        }
        if (relative_paths.contains(parsed.relative_file_path)) {
            result.conflicts += 1;
            result.skipped += 1;
            result.messages << QStringLiteral("Skipped duplicate Markdown path: %1").arg(parsed.relative_file_path);
            continue;
        }
        relative_paths.insert(parsed.relative_file_path);
        if (parsed.id.isEmpty()) {
            parsed.id = generatedImportId();
            result.conflicts += 1;
            result.messages << QStringLiteral("Generated missing id for %1.").arg(parsed.relative_file_path);
        }
        directory_to_id.insert(parsed.directory_key, parsed.id);
        parsed_prompts.push_back(parsed);
    }

    if (parsed_prompts.isEmpty()) {
        setError(error_message, result.errors > 0 ? result.messages.join(QStringLiteral("\n")) : QStringLiteral("No Markdown files were found in %1.").arg(folder_path));
        return result;
    }

    for (ParsedMarkdownPrompt &prompt : parsed_prompts) {
        const QString parent_dir_key = QFileInfo(prompt.directory_key).path();
        if (prompt.relative_file_path.endsWith(QStringLiteral("prompt.md"), Qt::CaseInsensitive) && directory_to_id.contains(parent_dir_key)) {
            prompt.source_parent_id = directory_to_id.value(parent_dir_key);
        } else if (!prompt.parent_id.isEmpty()) {
            prompt.source_parent_id = prompt.parent_id;
        }
    }

    std::sort(parsed_prompts.begin(), parsed_prompts.end(), [](const ParsedMarkdownPrompt &left, const ParsedMarkdownPrompt &right) {
        if (left.depth != right.depth) {
            return left.depth < right.depth;
        }
        return QString::localeAwareCompare(left.relative_file_path, right.relative_file_path) < 0;
    });

    QString local_error;
    QVector<PromptNode> existing_nodes = repository.loadNodes(&local_error);
    if (!local_error.isEmpty()) {
        setError(error_message, local_error);
        result.errors += 1;
        return result;
    }

    QSet<QString> used_ids;
    QHash<QString, QSet<QString>> titles_by_parent;
    if (mode != ImportMode::ReplaceLibrary) {
        for (const PromptNode &node : existing_nodes) {
            used_ids.insert(node.id);
            titles_by_parent[node.parent_id].insert(node.title.toCaseFolded());
        }
    }

    if (!repository.beginTransaction(&local_error)) {
        setError(error_message, local_error);
        result.errors += 1;
        return result;
    }

    bool ok = true;
    if (mode == ImportMode::ReplaceLibrary && !repository.clearAllNodes(&local_error)) {
        ok = false;
    }

    QHash<QString, QString> imported_id_to_new_id;
    if (ok) {
        for (ParsedMarkdownPrompt prompt : parsed_prompts) {
            QString new_id = prompt.id;
            if (used_ids.contains(new_id)) {
                result.conflicts += 1;
                result.messages << QStringLiteral("Regenerated conflicting id %1 from %2.").arg(new_id, prompt.relative_file_path);
                new_id = generatedImportId();
            }
            used_ids.insert(new_id);

            QString target_parent_id;
            if (!prompt.source_parent_id.isEmpty() && imported_id_to_new_id.contains(prompt.source_parent_id)) {
                target_parent_id = imported_id_to_new_id.value(prompt.source_parent_id);
            } else if (mode != ImportMode::ReplaceLibrary && !prompt.source_parent_id.isEmpty() && used_ids.contains(prompt.source_parent_id)) {
                target_parent_id = prompt.source_parent_id;
            } else if (mode == ImportMode::ImportUnderParent) {
                target_parent_id = parent_id;
            }

            bool renamed = false;
            const QString unique_title = uniqueTitleForParent(prompt.title, target_parent_id, titles_by_parent, &renamed);
            if (renamed) {
                result.conflicts += 1;
                result.messages << QStringLiteral("Renamed duplicate title '%1' under parent '%2'.").arg(prompt.title, target_parent_id);
            }
            titles_by_parent[target_parent_id].insert(unique_title.toCaseFolded());

            const QString created_at = prompt.created_at.isEmpty() ? nowUtcIso() : prompt.created_at;
            const QString updated_at = prompt.updated_at.isEmpty() ? created_at : prompt.updated_at;
            const auto created = repository.createNodeWithMetadata(new_id,
                                                                   target_parent_id,
                                                                   unique_title,
                                                                   prompt.body,
                                                                   prompt.description,
                                                                   prompt.tags,
                                                                   prompt.sort_order,
                                                                   prompt.map_x,
                                                                   prompt.map_y,
                                                                   created_at,
                                                                   updated_at,
                                                                   &local_error);
            if (!created.has_value()) {
                ok = false;
                break;
            }
            imported_id_to_new_id.insert(prompt.id, created->id);
            if (result.first_created_id.isEmpty()) {
                result.first_created_id = created->id;
            }
            result.created += 1;
        }
    }

    if (!ok) {
        repository.rollbackTransaction();
        result.errors += 1;
        setError(error_message, local_error.isEmpty() ? QStringLiteral("Markdown import failed.") : local_error);
        return result;
    }

    if (!repository.commitTransaction(&local_error)) {
        repository.rollbackTransaction();
        result.errors += 1;
        setError(error_message, local_error);
        return result;
    }

    return result;
}
