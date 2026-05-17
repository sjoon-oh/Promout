#include "prompt/promptcontroller.h"
#include "prompt/prompttreemodel.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QSet>
#include <QStringConverter>
#include <QTextStream>
#include <QVariantMap>

#include <algorithm>
#include <cmath>

namespace
{
int countWords(const QString &text)
{
    static const QRegularExpression word_expression(QStringLiteral("\\S+"));
    QRegularExpressionMatchIterator iterator = word_expression.globalMatch(text);
    int count = 0;
    while (iterator.hasNext()) {
        iterator.next();
        ++count;
    }
    return count;
}

QString normalizedExportFormat(const QString &format)
{
    const QString normalized = format.trimmed().toCaseFolded();
    if (normalized == QStringLiteral("markdown") || normalized == QStringLiteral("md")) {
        return QStringLiteral("markdown");
    }
    return QStringLiteral("text");
}

QString bodyPreview(const QString &body)
{
    QString preview = body.simplified();
    constexpr qsizetype kMaxPreviewLength = 120;
    if (preview.size() > kMaxPreviewLength) {
        preview = preview.left(kMaxPreviewLength - 1) + QStringLiteral("…");
    }
    return preview;
}

QString formatCompact(qint64 value)
{
    const char *units[] = {"", "K", "M", "B", "T"};
    int unit_index = 0;
    double scaled = static_cast<double>(value);
    double absolute_scaled = std::fabs(scaled);

    while (absolute_scaled >= 1000.0 && unit_index < 4) {
        scaled /= 1000.0;
        absolute_scaled /= 1000.0;
        ++unit_index;
    }

    if (unit_index == 0) {
        return QString::number(value);
    }
    return QStringLiteral("%1%2").arg(scaled, 0, 'f', 1).arg(QLatin1String(units[unit_index]));
}

qint64 chainCharacters(const QVector<PromptNode> &chain)
{
    qint64 count = 0;
    for (const PromptNode &node : chain) {
        count += node.body.size();
    }
    return count;
}

qint64 chainBytes(const QVector<PromptNode> &chain)
{
    qint64 count = 0;
    for (const PromptNode &node : chain) {
        count += node.body.toUtf8().size();
    }
    return count;
}

QString appendDatabaseExtension(QString path)
{
    if (path.endsWith(QStringLiteral(".sqlite3"), Qt::CaseInsensitive)
        || path.endsWith(QStringLiteral(".sqlite"), Qt::CaseInsensitive)
        || path.endsWith(QStringLiteral(".db"), Qt::CaseInsensitive)) {
        return path;
    }
    return path + QStringLiteral(".sqlite3");
}
} // namespace

PromptController::PromptController(PromptRepository *repository, PromptGraphModel *graph_model, PromptTreeModel *tree_model, QObject *parent)
    : QObject(parent)
    , repository_(repository)
    , graph_model_(graph_model)
    , tree_model_(tree_model)
{
}

QString PromptController::selectedPromptId() const
{
    return selected_prompt_id_;
}

QString PromptController::selectedTitle() const
{
    return selected_title_;
}

QString PromptController::selectedBody() const
{
    return selected_body_;
}

QString PromptController::selectedDescription() const
{
    return selected_description_;
}

QString PromptController::selectedTags() const
{
    return selected_tags_;
}

QString PromptController::selectedPromptPath() const
{
    const QVector<PromptNode> chain = selectedPromptChainNodes();
    QStringList titles;
    titles.reserve(chain.size());
    for (const PromptNode &node : chain) {
        titles.push_back(node.title);
    }
    return titles.join(QStringLiteral(" > "));
}

int PromptController::selectedPromptDepth() const
{
    const int chain_size = selectedPromptChainNodes().size();
    return chain_size > 0 ? chain_size - 1 : 0;
}

int PromptController::selectedCharacterCount() const
{
    return static_cast<int>(selected_body_.size());
}

int PromptController::selectedWordCount() const
{
    return countWords(selected_body_);
}

int PromptController::selectedEstimatedTokenCount() const
{
    if (selected_body_.isEmpty()) {
        return 0;
    }

    // Heuristic only: this is not tokenizer-specific. It is useful for quick UI status,
    // not for enforcing model context limits.
    return std::max(1, static_cast<int>((selected_body_.size() + 3) / 4));
}

int PromptController::selectedTextSizeBytes() const
{
    return static_cast<int>(selected_body_.toUtf8().size());
}

int PromptController::selectedChainCharacterCount() const
{
    return static_cast<int>(chainCharacters(selectedPromptChainNodes()));
}

int PromptController::selectedChainWordCount() const
{
    int count = 0;
    const QVector<PromptNode> chain = selectedPromptChainNodes();
    for (const PromptNode &node : chain) {
        count += countWords(node.body);
    }
    return count;
}

int PromptController::selectedChainEstimatedTokenCount() const
{
    const int characters = selectedChainCharacterCount();
    if (characters <= 0) {
        return 0;
    }
    return std::max(1, (characters + 3) / 4);
}

int PromptController::selectedChainTextSizeBytes() const
{
    return static_cast<int>(chainBytes(selectedPromptChainNodes()));
}

int PromptController::selectedParentCount() const
{
    return selectedPromptDepth();
}

int PromptController::selectedDirectChildCount() const
{
    if (graph_model_ == nullptr || selected_prompt_id_.isEmpty()) {
        return 0;
    }

    int count = 0;
    const QVector<PromptNode> nodes = graph_model_->nodes();
    for (const PromptNode &node : nodes) {
        if (node.parent_id == selected_prompt_id_) {
            ++count;
        }
    }
    return count;
}

int PromptController::selectedNeighborCount() const
{
    if (!hasSelection()) {
        return 0;
    }
    return selectedDirectChildCount() + (selectedParentCount() > 0 ? 1 : 0);
}

bool PromptController::hasSelection() const
{
    return !selected_prompt_id_.isEmpty();
}

QString PromptController::databasePath() const
{
    return repository_ == nullptr ? QString() : repository_->databasePath();
}

int PromptController::promptCount() const
{
    return prompt_count_;
}

bool PromptController::load()
{
    if (repository_ == nullptr || graph_model_ == nullptr) {
        reportError(QStringLiteral("PromptController is not initialized."));
        return false;
    }

    QString error_message;
    if (!repository_->open(QString(), &error_message)) {
        reportError(QStringLiteral("Could not open SQLite database: %1").arg(error_message));
        return false;
    }
    if (!repository_->initializeSchema(&error_message)) {
        reportError(QStringLiteral("Could not initialize SQLite schema: %1").arg(error_message));
        return false;
    }
    if (!repository_->seedIfEmpty(&error_message)) {
        reportError(QStringLiteral("Could not seed initial prompts: %1").arg(error_message));
        return false;
    }

    const bool loaded = refreshAndSelect(QString());
    if (loaded) {
        Q_EMIT userMessage(QStringLiteral("Loaded local SQLite prompt database."));
    }
    return loaded;
}

void PromptController::selectPrompt(const QString &id)
{
    if (graph_model_ == nullptr) {
        return;
    }

    graph_model_->selectPrompt(id);
    if (tree_model_ != nullptr) {
        tree_model_->selectPrompt(id);
    }
    updateSelectionFromModel();
}

void PromptController::createRootPrompt()
{
    if (repository_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }

    QString error_message;
    const auto node = repository_->createNode(QString(),
                                             QStringLiteral("Untitled prompt"),
                                             QStringLiteral("Write your prompt here."),
                                             QStringLiteral(""),
                                             QStringLiteral(""),
                                             &error_message);
    if (!node.has_value()) {
        reportError(QStringLiteral("Could not create root prompt: %1").arg(error_message));
        return;
    }

    if (refreshAndSelect(node->id)) {
        Q_EMIT userMessage(QStringLiteral("Created root prompt."));
    }
}

void PromptController::createBranchFromSelected()
{
    if (!hasSelection()) {
        createRootPrompt();
        return;
    }

    createBranchFromPrompt(selected_prompt_id_);
}

void PromptController::createBranchFromPrompt(const QString &id)
{
    if (repository_ == nullptr || graph_model_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }

    const auto parent_node = graph_model_->nodeById(id);
    if (!parent_node.has_value()) {
        reportError(QStringLiteral("The target prompt no longer exists."));
        return;
    }

    QString error_message;
    const auto node = repository_->createNode(parent_node->id,
                                             QStringLiteral("%1 Variant").arg(parent_node->title),
                                             parent_node->body,
                                             QStringLiteral("Variant branched from %1.").arg(parent_node->title),
                                             parent_node->tags,
                                             &error_message);
    if (!node.has_value()) {
        reportError(QStringLiteral("Could not create branch: %1").arg(error_message));
        return;
    }

    if (refreshAndSelect(node->id)) {
        Q_EMIT userMessage(QStringLiteral("Created branch from %1.").arg(parent_node->title));
    }
}

void PromptController::duplicateSelectedPromptAsSibling()
{
    if (!hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }

    duplicatePromptAsSibling(selected_prompt_id_);
}

void PromptController::duplicatePromptAsSibling(const QString &id)
{
    if (repository_ == nullptr || graph_model_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }

    const auto selected_node = graph_model_->nodeById(id);
    if (!selected_node.has_value()) {
        reportError(QStringLiteral("The selected prompt no longer exists."));
        return;
    }

    QString error_message;
    const auto duplicate = repository_->createNode(selected_node->parent_id,
                                                   QStringLiteral("%1 Copy").arg(selected_node->title),
                                                   selected_node->body,
                                                   selected_node->description,
                                                   selected_node->tags,
                                                   &error_message);
    if (!duplicate.has_value()) {
        reportError(QStringLiteral("Could not duplicate prompt: %1").arg(error_message));
        return;
    }

    if (refreshAndSelect(duplicate->id)) {
        Q_EMIT userMessage(QStringLiteral("Duplicated %1 as a sibling.").arg(selected_node->title));
    }
}

void PromptController::saveSelectedPrompt(const QString &title,
                                          const QString &body,
                                          const QString &description,
                                          const QString &tags)
{
    if (repository_ == nullptr || !hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }

    QString error_message;
    if (!repository_->updateNode(selected_prompt_id_, title, body, description, tags, &error_message)) {
        reportError(QStringLiteral("Could not save prompt: %1").arg(error_message));
        return;
    }

    if (refreshAndSelect(selected_prompt_id_)) {
        Q_EMIT userMessage(QStringLiteral("Saved %1.").arg(selected_title_));
    }
}

void PromptController::deleteSelectedPrompt()
{
    if (!hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }

    deletePrompt(selected_prompt_id_);
}

void PromptController::deletePrompt(const QString &id)
{
    if (repository_ == nullptr || graph_model_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }

    const QString deleting_id = id;
    const auto selected_node = graph_model_->nodeById(deleting_id);
    if (!selected_node.has_value()) {
        reportError(QStringLiteral("The selected prompt no longer exists."));
        return;
    }
    const QString deleting_title = selected_node->title;
    const QString fallback_id = selected_node.has_value() ? selected_node->parent_id : QString();

    QString error_message;
    if (!repository_->removeNode(deleting_id, &error_message)) {
        reportError(QStringLiteral("Could not delete prompt: %1").arg(error_message));
        return;
    }

    if (refreshAndSelect(fallback_id)) {
        Q_EMIT userMessage(QStringLiteral("Deleted %1.").arg(deleting_title));
    }
}

void PromptController::copySelectedPromptToClipboard()
{
    if (!hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }

    copyPromptToClipboard(selected_prompt_id_);
}

void PromptController::copyPromptToClipboard(const QString &id)
{
    if (graph_model_ == nullptr) {
        reportError(QStringLiteral("Prompt model is not initialized."));
        return;
    }

    const auto node = graph_model_->nodeById(id);
    if (!node.has_value()) {
        reportError(QStringLiteral("The selected prompt no longer exists."));
        return;
    }

    copyTextToClipboard(node->body, QStringLiteral("Copied %1 to clipboard.").arg(node->title));
}

void PromptController::copySelectedPromptWithAncestorsToClipboard()
{
    if (!hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }

    copyPromptWithAncestorsToClipboard(selected_prompt_id_);
}

void PromptController::copyPromptWithAncestorsToClipboard(const QString &id)
{
    if (graph_model_ == nullptr) {
        reportError(QStringLiteral("Prompt model is not initialized."));
        return;
    }

    const QVector<PromptNode> chain = promptChainNodes(id);
    if (chain.isEmpty()) {
        reportError(QStringLiteral("Could not resolve the selected prompt chain."));
        return;
    }

    const QString text = composePromptBodies(chain);
    copyTextToClipboard(text,
                        QStringLiteral("Copied %1 prompt parts from root to current prompt.").arg(chain.size()));
}

void PromptController::copySelectedPromptAsMarkdownToClipboard()
{
    if (!hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }

    copyPromptAsMarkdownToClipboard(selected_prompt_id_);
}

void PromptController::copyPromptAsMarkdownToClipboard(const QString &id)
{
    if (graph_model_ == nullptr) {
        reportError(QStringLiteral("Prompt model is not initialized."));
        return;
    }

    const auto selected_node = graph_model_->nodeById(id);
    if (!selected_node.has_value()) {
        reportError(QStringLiteral("The selected prompt no longer exists."));
        return;
    }

    copyTextToClipboard(composeMarkdownForNode(*selected_node), QStringLiteral("Copied current prompt as Markdown."));
}

void PromptController::copySelectedPromptPathToClipboard()
{
    if (!hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }

    copyPromptPathToClipboard(selected_prompt_id_);
}

void PromptController::copyPromptPathToClipboard(const QString &id)
{
    const QVector<PromptNode> chain = promptChainNodes(id);
    if (chain.isEmpty()) {
        reportError(QStringLiteral("Could not resolve the selected prompt chain."));
        return;
    }

    QStringList titles;
    titles.reserve(chain.size());
    for (const PromptNode &node : chain) {
        titles.push_back(node.title);
    }
    copyTextToClipboard(titles.join(QStringLiteral(" > ")), QStringLiteral("Copied prompt path to clipboard."));
}

void PromptController::moveSelectedPromptUnder(const QString &new_parent_id)
{
    if (repository_ == nullptr || graph_model_ == nullptr || !hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }
    if (new_parent_id.isEmpty() || !graph_model_->nodeById(new_parent_id).has_value()) {
        reportError(QStringLiteral("The target parent prompt no longer exists."));
        return;
    }
    if (new_parent_id == selected_prompt_id_) {
        reportError(QStringLiteral("A prompt cannot be moved under itself."));
        return;
    }
    if (isDescendantOf(new_parent_id, selected_prompt_id_)) {
        reportError(QStringLiteral("A prompt cannot be moved under one of its own descendants."));
        return;
    }

    const auto moving_node = graph_model_->nodeById(selected_prompt_id_);
    const auto parent_node = graph_model_->nodeById(new_parent_id);
    if (!moving_node.has_value() || !parent_node.has_value()) {
        reportError(QStringLiteral("The selected or target prompt no longer exists."));
        return;
    }
    QString error_message;
    if (!repository_->updateNodeParent(selected_prompt_id_, new_parent_id, &error_message)) {
        reportError(QStringLiteral("Could not move prompt: %1").arg(error_message));
        return;
    }

    if (refreshAndSelect(selected_prompt_id_)) {
        Q_EMIT userMessage(QStringLiteral("Moved %1 under %2.").arg(moving_node->title, parent_node->title));
    }
}

void PromptController::linkSelectedPromptBranchUnder(const QString &new_parent_id)
{
    if (repository_ == nullptr || graph_model_ == nullptr || !hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }
    if (new_parent_id.isEmpty() || !graph_model_->nodeById(new_parent_id).has_value()) {
        reportError(QStringLiteral("The target parent prompt no longer exists."));
        return;
    }
    if (new_parent_id == selected_prompt_id_) {
        reportError(QStringLiteral("A prompt cannot be linked under itself."));
        return;
    }
    if (isDescendantOf(new_parent_id, selected_prompt_id_)) {
        reportError(QStringLiteral("A prompt cannot be linked under one of its own descendants."));
        return;
    }

    const auto source_node = graph_model_->nodeById(selected_prompt_id_);
    const auto parent_node = graph_model_->nodeById(new_parent_id);
    if (!source_node.has_value() || !parent_node.has_value()) {
        reportError(QStringLiteral("The selected or target prompt no longer exists."));
        return;
    }
    QString error_message;
    const auto linked_root = copySubtreeUnder(selected_prompt_id_, new_parent_id, &error_message);
    if (!linked_root.has_value()) {
        reportError(QStringLiteral("Could not link prompt branch: %1").arg(error_message));
        return;
    }

    if (refreshAndSelect(linked_root->id)) {
        Q_EMIT userMessage(QStringLiteral("Copied %1 as a linked branch under %2.").arg(source_node->title, parent_node->title));
    }
}

void PromptController::movePromptInOverview(const QString &id, int x, int y)
{
    if (repository_ == nullptr || graph_model_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }
    if (id.isEmpty() || !graph_model_->nodeById(id).has_value()) {
        reportError(QStringLiteral("The prompt no longer exists."));
        return;
    }

    const int bounded_x = std::max(0, x);
    const int bounded_y = std::max(0, y);
    QString error_message;
    if (!repository_->updateNodeMapPosition(id, bounded_x, bounded_y, &error_message)) {
        reportError(QStringLiteral("Could not save overview position: %1").arg(error_message));
        return;
    }

    graph_model_->moveNode(id, bounded_x, bounded_y);
}

void PromptController::autoAlignOverview()
{
    if (repository_ == nullptr || graph_model_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }

    QString error_message;
    if (!repository_->clearAllNodeMapPositions(&error_message)) {
        reportError(QStringLiteral("Could not reset overview layout: %1").arg(error_message));
        return;
    }

    graph_model_->autoAlign();
    Q_EMIT userMessage(QStringLiteral("Overview layout reset to automatic alignment."));
}

void PromptController::exportSelectedPromptToFile(const QUrl &file_url, const QString &format)
{
    if (!hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }
    if (!file_url.isValid()) {
        reportError(QStringLiteral("No export destination was selected."));
        return;
    }

    const auto selected_node = graph_model_ == nullptr ? std::optional<PromptNode>() : graph_model_->nodeById(selected_prompt_id_);
    if (!selected_node.has_value()) {
        reportError(QStringLiteral("The selected prompt no longer exists."));
        return;
    }

    QString path = file_url.toLocalFile();
    if (path.isEmpty()) {
        reportError(QStringLiteral("Only local file exports are supported."));
        return;
    }

    const QString normalized_format = normalizedExportFormat(format);
    if (normalized_format == QStringLiteral("markdown") && !path.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        path.append(QStringLiteral(".md"));
    } else if (normalized_format == QStringLiteral("text") && !path.endsWith(QStringLiteral(".txt"), Qt::CaseInsensitive)) {
        path.append(QStringLiteral(".txt"));
    }

    const QFileInfo file_info(path);
    const QDir parent_dir = file_info.absoluteDir();
    if (!parent_dir.exists() && !QDir().mkpath(parent_dir.absolutePath())) {
        reportError(QStringLiteral("Could not create export directory: %1").arg(parent_dir.absolutePath()));
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        reportError(QStringLiteral("Could not open export file: %1").arg(file.errorString()));
        return;
    }

    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    if (normalized_format == QStringLiteral("markdown")) {
        stream << composeMarkdownForNode(*selected_node);
    } else {
        stream << selected_node->body;
    }
    stream.flush();

    if (file.error() != QFileDevice::NoError) {
        reportError(QStringLiteral("Could not write export file: %1").arg(file.errorString()));
        return;
    }

    Q_EMIT userMessage(QStringLiteral("Exported %1 to %2.").arg(selected_node->title, path));
}


void PromptController::exportDatabaseToFile(const QUrl &file_url)
{
    if (repository_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }
    if (!file_url.isValid()) {
        reportError(QStringLiteral("No database export destination was selected."));
        return;
    }

    QString path = file_url.toLocalFile();
    if (path.isEmpty()) {
        reportError(QStringLiteral("Only local database exports are supported."));
        return;
    }
    path = appendDatabaseExtension(path);

    QString error_message;
    if (!repository_->exportDatabaseToFile(path, &error_message)) {
        reportError(QStringLiteral("Could not export database: %1").arg(error_message));
        return;
    }
    Q_EMIT userMessage(QStringLiteral("Exported database to %1.").arg(path));
}

void PromptController::importDatabaseFromFile(const QUrl &file_url)
{
    if (repository_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }
    if (!file_url.isValid()) {
        reportError(QStringLiteral("No database import file was selected."));
        return;
    }

    const QString path = file_url.toLocalFile();
    if (path.isEmpty()) {
        reportError(QStringLiteral("Only local database imports are supported."));
        return;
    }

    QString error_message;
    if (!repository_->replaceDatabaseWithFile(path, &error_message)) {
        reportError(QStringLiteral("Could not import database: %1").arg(error_message));
        return;
    }

    if (refreshAndSelect(QString())) {
        Q_EMIT userMessage(QStringLiteral("Imported database from %1.").arg(path));
    }
}

QString PromptController::compactCount(qint64 value) const
{
    return formatCompact(value);
}

QString PromptController::compactBytes(qint64 value) const
{
    return QStringLiteral("%1B").arg(formatCompact(value));
}

void PromptController::copyPromptSelectionToClipboard(const QStringList &ids)
{
    if (!hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }

    QSet<QString> selected_ids;
    for (const QString &id : ids) {
        selected_ids.insert(id);
    }
    if (selected_ids.isEmpty()) {
        reportError(QStringLiteral("Choose at least one prompt part to copy."));
        return;
    }

    QVector<PromptNode> selected_nodes;
    const QVector<PromptNode> chain = selectedPromptChainNodes();
    for (const PromptNode &node : chain) {
        if (selected_ids.contains(node.id)) {
            selected_nodes.push_back(node);
        }
    }

    if (selected_nodes.isEmpty()) {
        reportError(QStringLiteral("The selected prompt parts are no longer available."));
        return;
    }

    const QString text = composePromptBodies(selected_nodes);
    copyTextToClipboard(text, QStringLiteral("Copied %1 selected prompt parts to clipboard.").arg(selected_nodes.size()));
}

QVariantList PromptController::selectedPromptChain() const
{
    QVariantList items;
    const QVector<PromptNode> chain = selectedPromptChainNodes();
    items.reserve(chain.size());

    for (int index = 0; index < chain.size(); ++index) {
        const PromptNode &node = chain.at(index);
        QVariantMap item;
        item.insert(QStringLiteral("id"), node.id);
        item.insert(QStringLiteral("title"), node.title);
        item.insert(QStringLiteral("bodyPreview"), bodyPreview(node.body));
        item.insert(QStringLiteral("depth"), index);
        item.insert(QStringLiteral("isCurrent"), node.id == selected_prompt_id_);
        items.push_back(item);
    }

    return items;
}

bool PromptController::refreshAndSelect(const QString &preferred_id)
{
    if (repository_ == nullptr || graph_model_ == nullptr) {
        reportError(QStringLiteral("PromptController is not initialized."));
        return false;
    }

    QString error_message;
    const QVector<PromptNode> nodes = repository_->loadNodes(&error_message);
    if (!error_message.isEmpty()) {
        reportError(QStringLiteral("Could not load prompts: %1").arg(error_message));
        return false;
    }

    const int old_prompt_count = prompt_count_;
    prompt_count_ = nodes.size();

    graph_model_->setNodes(nodes);
    if (tree_model_ != nullptr) {
        tree_model_->setNodes(nodes);
    }

    if (old_prompt_count != prompt_count_) {
        Q_EMIT promptCountChanged();
    }

    QString id_to_select = preferred_id;
    if (id_to_select.isEmpty() || !graph_model_->nodeById(id_to_select).has_value()) {
        const auto first_node = graph_model_->firstVisibleNode();
        id_to_select = first_node.has_value() ? first_node->id : QString();
    }

    graph_model_->selectPrompt(id_to_select);
    if (tree_model_ != nullptr) {
        tree_model_->selectPrompt(id_to_select);
    }
    updateSelectionFromModel();
    return true;
}

void PromptController::updateSelectionFromModel()
{
    if (graph_model_ == nullptr) {
        return;
    }

    const QString id = graph_model_->selectedPromptId();
    const auto node = graph_model_->nodeById(id);

    if (!node.has_value()) {
        selected_prompt_id_.clear();
        selected_title_.clear();
        selected_body_.clear();
        selected_description_.clear();
        selected_tags_.clear();
        if (tree_model_ != nullptr) {
            tree_model_->selectPrompt(QString());
        }
        Q_EMIT selectedPromptChanged();
        return;
    }

    selected_prompt_id_ = node->id;
    if (tree_model_ != nullptr) {
        tree_model_->selectPrompt(selected_prompt_id_);
    }
    selected_title_ = node->title;
    selected_body_ = node->body;
    selected_description_ = node->description;
    selected_tags_ = node->tags;
    Q_EMIT selectedPromptChanged();
}

void PromptController::reportError(const QString &message)
{
    Q_EMIT errorOccurred(message);
}

QVector<PromptNode> PromptController::selectedPromptChainNodes() const
{
    return promptChainNodes(selected_prompt_id_);
}

QVector<PromptNode> PromptController::promptChainNodes(const QString &id) const
{
    QVector<PromptNode> chain;
    if (graph_model_ == nullptr || id.isEmpty()) {
        return chain;
    }

    QString current_id = id;
    QSet<QString> visited;
    while (!current_id.isEmpty() && !visited.contains(current_id)) {
        visited.insert(current_id);
        const auto node = graph_model_->nodeById(current_id);
        if (!node.has_value()) {
            break;
        }
        chain.push_back(*node);
        current_id = node->parent_id;
    }

    std::reverse(chain.begin(), chain.end());
    return chain;
}

bool PromptController::isDescendantOf(const QString &candidate_id, const QString &ancestor_id) const
{
    if (graph_model_ == nullptr || candidate_id.isEmpty() || ancestor_id.isEmpty()) {
        return false;
    }

    QString current_id = candidate_id;
    QSet<QString> visited;
    while (!current_id.isEmpty() && !visited.contains(current_id)) {
        if (current_id == ancestor_id) {
            return true;
        }
        visited.insert(current_id);
        const auto node = graph_model_->nodeById(current_id);
        if (!node.has_value()) {
            break;
        }
        current_id = node->parent_id;
    }
    return false;
}

std::optional<PromptNode> PromptController::copySubtreeUnder(const QString &source_id, const QString &new_parent_id, QString *error_message)
{
    if (repository_ == nullptr || graph_model_ == nullptr) {
        if (error_message != nullptr) {
            *error_message = QStringLiteral("PromptController is not initialized.");
        }
        return std::nullopt;
    }

    const auto source_node = graph_model_->nodeById(source_id);
    if (!source_node.has_value()) {
        if (error_message != nullptr) {
            *error_message = QStringLiteral("Source prompt no longer exists.");
        }
        return std::nullopt;
    }

    const QVector<PromptNode> all_nodes = graph_model_->nodes();
    QVector<PromptNode> children;
    for (const PromptNode &node : all_nodes) {
        if (node.parent_id == source_id) {
            children.push_back(node);
        }
    }
    std::sort(children.begin(), children.end(), [](const PromptNode &left, const PromptNode &right) {
        if (left.sort_order != right.sort_order) {
            return left.sort_order < right.sort_order;
        }
        return QString::localeAwareCompare(left.title, right.title) < 0;
    });

    const bool copying_root = source_node->id == selected_prompt_id_;
    const QString title = copying_root ? QStringLiteral("%1 Linked Copy").arg(source_node->title) : source_node->title;
    const auto copied_node = repository_->createNode(new_parent_id,
                                                    title,
                                                    source_node->body,
                                                    source_node->description,
                                                    source_node->tags,
                                                    error_message);
    if (!copied_node.has_value()) {
        return std::nullopt;
    }

    for (const PromptNode &child : children) {
        if (!copySubtreeUnder(child.id, copied_node->id, error_message).has_value()) {
            return std::nullopt;
        }
    }

    return copied_node;
}

QString PromptController::composePromptBodies(const QVector<PromptNode> &nodes) const
{
    QStringList parts;
    parts.reserve(nodes.size());
    for (const PromptNode &node : nodes) {
        const QString body = node.body.trimmed();
        if (!body.isEmpty()) {
            parts.push_back(body);
        }
    }
    return parts.join(QStringLiteral("\n\n"));
}

QString PromptController::composeMarkdownForNode(const PromptNode &node) const
{
    QStringList lines;
    lines << QStringLiteral("# %1").arg(node.title.trimmed().isEmpty() ? QStringLiteral("Untitled prompt") : node.title.trimmed());
    lines << QString();

    if (!node.tags.trimmed().isEmpty()) {
        lines << QStringLiteral("**Tags:** %1").arg(node.tags.trimmed());
        lines << QString();
    }

    if (!node.description.trimmed().isEmpty()) {
        lines << QStringLiteral("## Description");
        lines << node.description.trimmed();
        lines << QString();
    }

    lines << QStringLiteral("## Prompt");
    lines << node.body;
    lines << QString();
    return lines.join(QStringLiteral("\n"));
}

bool PromptController::copyTextToClipboard(const QString &text, const QString &success_message)
{
    if (text.trimmed().isEmpty()) {
        reportError(QStringLiteral("There is no prompt text to copy."));
        return false;
    }

    QClipboard *clipboard = QGuiApplication::clipboard();
    if (clipboard == nullptr) {
        reportError(QStringLiteral("Clipboard is not available."));
        return false;
    }

    clipboard->setText(text);
    Q_EMIT userMessage(success_message);
    return true;
}
