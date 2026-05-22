#include "prompt/promptcontroller.h"
#include "prompt/promptcommandregistry.h"
#include "prompt/promptmarkdownworkspace.h"
#include "prompt/prompttreemodel.h"

#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStringConverter>
#include <QTextStream>
#include <QVariantMap>
#include <QFile>

#if defined(Q_OS_MACOS)
#include <mach/mach.h>
#elif defined(Q_OS_LINUX)
#include <unistd.h>
#endif

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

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


QString normalizeTagFilterName(QString tag)
{
    tag = tag.trimmed();
    while (tag.startsWith(QLatin1Char('#'))) {
        tag.remove(0, 1);
        tag = tag.trimmed();
    }
    return tag.simplified();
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
        count += node.effectiveBody().size();
    }
    return count;
}

qint64 chainBytes(const QVector<PromptNode> &chain)
{
    qint64 count = 0;
    for (const PromptNode &node : chain) {
        count += node.effectiveBody().toUtf8().size();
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

QString localFolderPathFromUrl(const QUrl &folder_url)
{
    if (!folder_url.isValid()) {
        return QString();
    }
    return folder_url.toLocalFile();
}

QString importSummaryText(const PromptMarkdownWorkspace::ImportResult &result)
{
    QStringList parts;
    parts << QStringLiteral("created %1").arg(result.created);
    if (result.conflicts > 0) {
        parts << QStringLiteral("conflicts %1").arg(result.conflicts);
    }
    if (result.skipped > 0) {
        parts << QStringLiteral("skipped %1").arg(result.skipped);
    }
    return parts.join(QStringLiteral(", "));
}

qint64 currentProcessResidentBytes()
{
#if defined(Q_OS_MACOS)
    mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    const kern_return_t result = task_info(mach_task_self(),
                                           MACH_TASK_BASIC_INFO,
                                           reinterpret_cast<task_info_t>(&info),
                                           &count);
    if (result == KERN_SUCCESS) {
        return static_cast<qint64>(info.resident_size);
    }
    return -1;
#elif defined(Q_OS_LINUX)
    QFile file(QStringLiteral("/proc/self/statm"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return -1;
    }
    const QByteArray line = file.readLine().trimmed();
    const QList<QByteArray> parts = line.split(' ');
    if (parts.size() < 2) {
        return -1;
    }
    bool ok = false;
    const qint64 resident_pages = parts.at(1).toLongLong(&ok);
    if (!ok || resident_pages < 0) {
        return -1;
    }
    const long page_size = sysconf(_SC_PAGESIZE);
    if (page_size <= 0) {
        return -1;
    }
    return resident_pages * static_cast<qint64>(page_size);
#else
    return -1;
#endif
}
} // namespace

PromptController::PromptController(PromptRepository *repository, PromptGraphModel *graph_model, PromptTreeModel *tree_model, QObject *parent)
    : QObject(parent)
    , repository_(repository)
    , graph_model_(graph_model)
    , tree_model_(tree_model)
{
    if (graph_model_ != nullptr) {
        graph_model_->setRepository(repository_);
    }
    memory_usage_timer_.setInterval(2000);
    memory_usage_timer_.setSingleShot(false);
    connect(&memory_usage_timer_, &QTimer::timeout, this, &PromptController::refreshApproximateMemoryUsage);
    memory_usage_timer_.start();
    refreshApproximateMemoryUsage();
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

bool PromptController::selectedIsLinkedPrompt() const
{
    return selected_is_linked_prompt_;
}

QString PromptController::selectedLinkTargetId() const
{
    return selected_link_target_id_;
}

QString PromptController::selectedLinkTargetTitle() const
{
    return selected_link_target_title_;
}

bool PromptController::selectedLinkBroken() const
{
    return selected_link_broken_;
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
        count += countWords(node.effectiveBody());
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

int PromptController::databaseSchemaVersion() const
{
    return database_schema_version_;
}

int PromptController::trashCount() const
{
    return trash_count_;
}

bool PromptController::trashMode() const
{
    return trash_mode_;
}

bool PromptController::canUndo() const
{
    return !undo_stack_.isEmpty();
}

bool PromptController::canRedo() const
{
    return !redo_stack_.isEmpty();
}

QString PromptController::undoText() const
{
    return undo_stack_.isEmpty() ? QString() : undo_stack_.last().text;
}

QString PromptController::redoText() const
{
    return redo_stack_.isEmpty() ? QString() : redo_stack_.last().text;
}

int PromptController::selectedRevisionCount() const
{
    if (repository_ == nullptr || selected_prompt_id_.isEmpty()) {
        return 0;
    }
    QString error_message;
    const QVector<PromptRevision> revisions = repository_->loadRevisions(selected_prompt_id_, &error_message);
    return error_message.isEmpty() ? revisions.size() : 0;
}


QStringList PromptController::allTags() const
{
    return all_tags_;
}

QString PromptController::tagFilter() const
{
    return tag_filter_;
}

QString PromptController::approximateMemoryUsage() const
{
    return approximate_memory_usage_;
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
    const int loaded_schema_version = repository_->schemaVersion(&error_message);
    if (loaded_schema_version < 0) {
        reportError(QStringLiteral("Could not read SQLite schema version: %1").arg(error_message));
        return false;
    }
    if (database_schema_version_ != loaded_schema_version) {
        database_schema_version_ = loaded_schema_version;
        Q_EMIT databaseSchemaVersionChanged();
    }
    if (!repository_->seedIfEmpty(&error_message)) {
        reportError(QStringLiteral("Could not seed initial prompts: %1").arg(error_message));
        return false;
    }

    refreshCounts();
    const bool loaded = refreshAndSelect(QString());
    if (loaded) {
        Q_EMIT userMessage(QStringLiteral("Loaded local SQLite prompt database."));
    }
    return loaded;
}

void PromptController::showLibrary()
{
    if (!trash_mode_) {
        return;
    }
    trash_mode_ = false;
    Q_EMIT trashModeChanged();
    const bool refreshed = refreshAndSelect(QString());
    static_cast<void>(refreshed);
}

void PromptController::showTrash()
{
    if (trash_mode_) {
        return;
    }
    clearTagFilter();
    trash_mode_ = true;
    Q_EMIT trashModeChanged();
    const bool refreshed = refreshAndSelect(QString());
    static_cast<void>(refreshed);
}

void PromptController::undo()
{
    if (undo_stack_.isEmpty()) {
        return;
    }
    UndoCommand command = undo_stack_.takeLast();
    if (runUndoCommand(command, false)) {
        redo_stack_.push_back(command);
        Q_EMIT undoRedoChanged();
    } else {
        undo_stack_.push_back(command);
        Q_EMIT undoRedoChanged();
    }
}

void PromptController::redo()
{
    if (redo_stack_.isEmpty()) {
        return;
    }
    UndoCommand command = redo_stack_.takeLast();
    if (runUndoCommand(command, true)) {
        undo_stack_.push_back(command);
        Q_EMIT undoRedoChanged();
    } else {
        redo_stack_.push_back(command);
        Q_EMIT undoRedoChanged();
    }
}

void PromptController::selectPrompt(const QString &id)
{
    if (graph_model_ == nullptr) {
        return;
    }

    const QString normalized_id = id.trimmed();
    graph_model_->selectPrompt(normalized_id);
    if (tree_model_ != nullptr) {
        tree_model_->selectPrompt(normalized_id);
    }
    updateSelectionFromModel();
}

void PromptController::clearSelection()
{
    selectPrompt(QString());
}

void PromptController::setSearchText(const QString &search_text)
{
    applySearchTextToModel(search_text);
}

void PromptController::setSearchMode(int search_mode)
{
    if (graph_model_ == nullptr) {
        return;
    }

    graph_model_->setSearchMode(search_mode);
}

void PromptController::clearSearch()
{
    applySearchTextToModel(QString());
}

void PromptController::selectNextSearchResult()
{
    if (graph_model_ == nullptr) {
        return;
    }

    const QString selected_id = graph_model_->selectNextSearchResult();
    if (selected_id.isEmpty()) {
        return;
    }
    if (tree_model_ != nullptr) {
        tree_model_->selectPrompt(selected_id);
    }
    updateSelectionFromModel();
}

void PromptController::selectPreviousSearchResult()
{
    if (graph_model_ == nullptr) {
        return;
    }

    const QString selected_id = graph_model_->selectPreviousSearchResult();
    if (selected_id.isEmpty()) {
        return;
    }
    if (tree_model_ != nullptr) {
        tree_model_->selectPrompt(selected_id);
    }
    updateSelectionFromModel();
}

QString PromptController::createRootPrompt()
{
    if (repository_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return QString();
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
        return QString();
    }

    const PromptNode created_node = *node;
    pushUndoCommand(UndoCommand{
        QStringLiteral("Create Root Prompt"),
        [this, id = created_node.id](QString *error) { return repository_->permanentlyRemoveNode(id, error); },
        [this, created_node](QString *error) {
            return repository_->createNodeWithMetadata(created_node.id,
                                                       created_node.parent_id,
                                                       created_node.title,
                                                       created_node.body,
                                                       created_node.description,
                                                       created_node.tags,
                                                       created_node.sort_order,
                                                       created_node.map_x,
                                                       created_node.map_y,
                                                       created_node.created_at,
                                                       created_node.updated_at,
                                                       error).has_value();
        },
        []() { return QString(); },
        [id = created_node.id]() { return id; }
    });

    if (refreshAndSelect(node->id)) {
        Q_EMIT userMessage(QStringLiteral("Created root prompt."));
        return node->id;
    }
    return QString();
}

QString PromptController::createBranchFromSelected()
{
    if (!hasSelection()) {
        return createRootPrompt();
    }
    if (graph_model_ != nullptr && graph_model_->isNodeLocked(selected_prompt_id_)) {
        reportError(QStringLiteral("Locked prompts cannot be branched."));
        return QString();
    }

    return createBranchFromPrompt(selected_prompt_id_);
}

QString PromptController::createBranchFromPrompt(const QString &id)
{
    if (repository_ == nullptr || graph_model_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return QString();
    }

    const auto parent_node = graph_model_->nodeById(id.trimmed());
    if (!parent_node.has_value()) {
        reportError(QStringLiteral("The target prompt no longer exists."));
        return QString();
    }
    if (graph_model_->isNodeLocked(parent_node->id)) {
        reportError(QStringLiteral("Locked prompts cannot be branched."));
        return QString();
    }
    if (parent_node->hasBrokenLink()) {
        reportError(QStringLiteral("Cannot branch from a broken prompt reference."));
        return QString();
    }

    QString error_message;
    const auto node = repository_->createNode(parent_node->id,
                                             QStringLiteral("%1 Variant").arg(parent_node->title),
                                             parent_node->effectiveBody(),
                                             QStringLiteral("Variant branched from %1.").arg(parent_node->title),
                                             parent_node->effectiveTags(),
                                             &error_message);
    if (!node.has_value()) {
        reportError(QStringLiteral("Could not create branch: %1").arg(error_message));
        return QString();
    }

    const PromptNode created_node = *node;
    pushUndoCommand(UndoCommand{
        QStringLiteral("Create Branch"),
        [this, id = created_node.id](QString *error) { return repository_->permanentlyRemoveNode(id, error); },
        [this, created_node](QString *error) {
            return repository_->createNodeWithMetadata(created_node.id,
                                                       created_node.parent_id,
                                                       created_node.title,
                                                       created_node.body,
                                                       created_node.description,
                                                       created_node.tags,
                                                       created_node.sort_order,
                                                       created_node.map_x,
                                                       created_node.map_y,
                                                       created_node.created_at,
                                                       created_node.updated_at,
                                                       error).has_value();
        },
        [parent_id = created_node.parent_id]() { return parent_id; },
        [id = created_node.id]() { return id; }
    });

    if (refreshAndSelect(node->id)) {
        Q_EMIT userMessage(QStringLiteral("Created branch from %1.").arg(parent_node->title));
        return node->id;
    }
    return QString();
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
    if (selected_node->hasBrokenLink()) {
        reportError(QStringLiteral("Cannot duplicate a broken prompt reference."));
        return;
    }

    QString error_message;
    const auto duplicate = repository_->createNode(selected_node->parent_id,
                                                   QStringLiteral("%1 Copy").arg(selected_node->title),
                                                   selected_node->effectiveBody(),
                                                   selected_node->effectiveDescription(),
                                                   selected_node->effectiveTags(),
                                                   &error_message);
    if (!duplicate.has_value()) {
        reportError(QStringLiteral("Could not duplicate prompt: %1").arg(error_message));
        return;
    }

    const PromptNode created_node = *duplicate;
    pushUndoCommand(UndoCommand{
        QStringLiteral("Duplicate Prompt"),
        [this, id = created_node.id](QString *error) { return repository_->permanentlyRemoveNode(id, error); },
        [this, created_node](QString *error) {
            return repository_->createNodeWithMetadata(created_node.id,
                                                       created_node.parent_id,
                                                       created_node.title,
                                                       created_node.body,
                                                       created_node.description,
                                                       created_node.tags,
                                                       created_node.sort_order,
                                                       created_node.map_x,
                                                       created_node.map_y,
                                                       created_node.created_at,
                                                       created_node.updated_at,
                                                       error).has_value();
        },
        [parent_id = created_node.parent_id]() { return parent_id; },
        [id = created_node.id]() { return id; }
    });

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

    const auto before = graph_model_ == nullptr ? std::optional<PromptNode>() : graph_model_->nodeById(selected_prompt_id_);
    if (!before.has_value()) {
        reportError(QStringLiteral("The selected prompt no longer exists."));
        return;
    }
    if (graph_model_ != nullptr && graph_model_->isNodeLocked(selected_prompt_id_)) {
        reportError(QStringLiteral("Locked prompts cannot be edited."));
        return;
    }

    const QString id = selected_prompt_id_;
    const QString new_title = title.trimmed().isEmpty() ? QStringLiteral("Untitled prompt") : title.trimmed();
    QString new_body = body;
    QString new_description = description;
    QString new_tags = tags;

    if (before->isLinked()) {
        const bool content_changed = body != before->effectiveBody()
            || description != before->effectiveDescription()
            || tags != before->effectiveTags();
        if (content_changed) {
            reportError(QStringLiteral("Linked prompt aliases cannot edit original content. Open the original or unlink first."));
            return;
        }
        new_body = before->body;
        new_description = before->description;
        new_tags = before->tags;
    }

    QString error_message;
    if (!repository_->updateNode(id, new_title, new_body, new_description, new_tags, &error_message)) {
        reportError(QStringLiteral("Could not save prompt: %1").arg(error_message));
        return;
    }

    if (before->title != new_title || before->body != new_body || before->description != new_description || before->tags != new_tags) {
        const PromptNode previous_node = *before;
        pushUndoCommand(UndoCommand{
            QStringLiteral("Edit Prompt"),
            [this, previous_node](QString *error) {
                return repository_->updateNode(previous_node.id,
                                               previous_node.title,
                                               previous_node.body,
                                               previous_node.description,
                                               previous_node.tags,
                                               error);
            },
            [this, id, new_title, new_body, new_description, new_tags](QString *error) {
                return repository_->updateNode(id, new_title, new_body, new_description, new_tags, error);
            },
            [id]() { return id; },
            [id]() { return id; }
        });
    }

    if (refreshAndSelect(id)) {
        Q_EMIT revisionHistoryChanged();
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
    if (!repository_->trashNode(deleting_id, &error_message)) {
        reportError(QStringLiteral("Could not move prompt to Trash: %1").arg(error_message));
        return;
    }

    pushUndoCommand(UndoCommand{
        QStringLiteral("Move Prompt to Trash"),
        [this, deleting_id](QString *error) { return repository_->restoreNode(deleting_id, error); },
        [this, deleting_id](QString *error) { return repository_->trashNode(deleting_id, error); },
        [deleting_id]() { return deleting_id; },
        [fallback_id]() { return fallback_id; }
    });

    refreshCounts();
    if (refreshAndSelect(fallback_id)) {
        Q_EMIT userMessage(QStringLiteral("Moved %1 to Trash.").arg(deleting_title));
    }
}

void PromptController::restorePrompt(const QString &id)
{
    if (repository_ == nullptr || id.isEmpty()) {
        reportError(QStringLiteral("No trashed prompt is selected."));
        return;
    }

    QString error_message;
    if (!repository_->restoreNode(id, &error_message)) {
        reportError(QStringLiteral("Could not restore prompt: %1").arg(error_message));
        return;
    }

    pushUndoCommand(UndoCommand{
        QStringLiteral("Restore Prompt"),
        [this, id](QString *error) { return repository_->trashNode(id, error); },
        [this, id](QString *error) { return repository_->restoreNode(id, error); },
        [id]() { return id; },
        [id]() { return id; },
        true,
        false
    });

    const bool was_trash_mode = trash_mode_;
    trash_mode_ = false;
    if (was_trash_mode) {
        Q_EMIT trashModeChanged();
    }
    refreshCounts();
    if (refreshAndSelect(id)) {
        Q_EMIT userMessage(QStringLiteral("Restored prompt from Trash."));
    }
}

void PromptController::permanentlyDeletePrompt(const QString &id)
{
    if (repository_ == nullptr || id.isEmpty()) {
        reportError(QStringLiteral("No trashed prompt is selected."));
        return;
    }

    QString error_message;
    if (!repository_->permanentlyRemoveNode(id, &error_message)) {
        reportError(QStringLiteral("Could not permanently delete prompt: %1").arg(error_message));
        return;
    }

    refreshCounts();
    if (refreshAndSelect(QString())) {
        Q_EMIT userMessage(QStringLiteral("Permanently deleted prompt."));
    }
}

int PromptController::subtreeCount(const QString &id) const
{
    if (repository_ == nullptr || id.isEmpty()) {
        return 0;
    }
    QString error_message;
    const int count = repository_->subtreeCount(id, &error_message);
    return count < 0 ? 0 : count;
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

    if (node->hasBrokenLink()) {
        reportError(QStringLiteral("Cannot copy %1 because its prompt reference is broken.").arg(node->title));
        return;
    }

    const QString text = node->effectiveBody();
    if (copyTextToClipboard(text, QStringLiteral("Copied %1 to clipboard.").arg(node->title))) {
        QString usage_error;
        const bool recorded = repository_ != nullptr
                              && repository_->recordPromptUsageEvent(node->id,
                                                                     QStringLiteral("copy"),
                                                                     text.size(),
                                                                     std::max(1, static_cast<int>((text.size() + 3) / 4)),
                                                                     &usage_error);
        static_cast<void>(recorded);
    }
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

    QString compose_error;
    const auto text = composePromptBodies(chain, &compose_error);
    if (!text.has_value()) {
        reportError(compose_error.isEmpty() ? QStringLiteral("Could not assemble prompt chain.") : compose_error);
        return;
    }
    if (copyTextToClipboard(*text,
                            QStringLiteral("Copied %1 prompt parts from root to current prompt.").arg(chain.size()))) {
        QString usage_error;
        const bool recorded = repository_ != nullptr
                              && repository_->recordPromptUsageEvent(id,
                                                                     QStringLiteral("copy_chain"),
                                                                     text->size(),
                                                                     std::max(1, static_cast<int>((text->size() + 3) / 4)),
                                                                     &usage_error);
        static_cast<void>(recorded);
    }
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

    if (selected_node->hasBrokenLink()) {
        reportError(QStringLiteral("Cannot export %1 because its prompt reference is broken.").arg(selected_node->title));
        return;
    }
    const QString text = composeMarkdownForNode(*selected_node);
    if (copyTextToClipboard(text, QStringLiteral("Copied current prompt as Markdown."))) {
        QString usage_error;
        const bool recorded = repository_ != nullptr
                              && repository_->recordPromptUsageEvent(selected_node->id,
                                                                     QStringLiteral("copy_markdown"),
                                                                     text.size(),
                                                                     std::max(1, static_cast<int>((text.size() + 3) / 4)),
                                                                     &usage_error);
        static_cast<void>(recorded);
    }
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
    const QString text = titles.join(QStringLiteral(" > "));
    if (copyTextToClipboard(text, QStringLiteral("Copied prompt path to clipboard."))) {
        QString usage_error;
        const bool recorded = repository_ != nullptr
                              && repository_->recordPromptUsageEvent(id,
                                                                     QStringLiteral("copy_path"),
                                                                     text.size(),
                                                                     std::max(1, static_cast<int>((text.size() + 3) / 4)),
                                                                     &usage_error);
        static_cast<void>(recorded);
    }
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
    if (graph_model_->isNodeLocked(moving_node->id)) {
        reportError(QStringLiteral("Locked prompts cannot be moved."));
        return;
    }
    const QString moving_id = selected_prompt_id_;
    const QString old_parent_id = moving_node->parent_id;
    QString error_message;
    if (!repository_->updateNodeParent(moving_id, new_parent_id, &error_message)) {
        reportError(QStringLiteral("Could not move prompt: %1").arg(error_message));
        return;
    }

    pushUndoCommand(UndoCommand{
        QStringLiteral("Move Prompt"),
        [this, moving_id, old_parent_id](QString *error) { return repository_->updateNodeParent(moving_id, old_parent_id, error); },
        [this, moving_id, new_parent_id](QString *error) { return repository_->updateNodeParent(moving_id, new_parent_id, error); },
        [moving_id]() { return moving_id; },
        [moving_id]() { return moving_id; }
    });

    if (refreshAndSelect(moving_id)) {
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
    const auto source_node = graph_model_->nodeById(selected_prompt_id_);
    const auto parent_node = graph_model_->nodeById(new_parent_id);
    if (!source_node.has_value() || !parent_node.has_value()) {
        reportError(QStringLiteral("The selected or target prompt no longer exists."));
        return;
    }

    const QString source_id = selected_prompt_id_;
    const QString effective_source_id = source_node->isLinked() ? source_node->link_target_id : source_id;
    if (new_parent_id == source_id || (!effective_source_id.isEmpty() && new_parent_id == effective_source_id)) {
        reportError(QStringLiteral("A prompt cannot be linked under itself."));
        return;
    }
    if (isDescendantOf(new_parent_id, source_id)
        || (!effective_source_id.isEmpty() && effective_source_id != source_id && isDescendantOf(new_parent_id, effective_source_id))) {
        reportError(QStringLiteral("Linking a prompt under its own target subtree would create a circular rendered chain."));
        return;
    }

    auto alias_id = std::make_shared<QString>();
    QString error_message;
    const auto alias_node = repository_->createLinkedNode(new_parent_id,
                                                          source_id,
                                                          QStringLiteral("%1 Reference").arg(source_node->title),
                                                          &error_message);
    if (!alias_node.has_value()) {
        reportError(QStringLiteral("Could not create prompt reference: %1").arg(error_message));
        return;
    }
    *alias_id = alias_node->id;

    pushUndoCommand(UndoCommand{
        QStringLiteral("Create Prompt Reference"),
        [this, alias_id](QString *error) {
            return !alias_id->isEmpty() && repository_->permanentlyRemoveNode(*alias_id, error);
        },
        [this, source_id, new_parent_id, source_title = source_node->title, alias_id](QString *error) {
            const auto alias = repository_->createLinkedNode(new_parent_id,
                                                            source_id,
                                                            QStringLiteral("%1 Reference").arg(source_title),
                                                            error);
            if (!alias.has_value()) {
                return false;
            }
            *alias_id = alias->id;
            return true;
        },
        [new_parent_id]() { return new_parent_id; },
        [alias_id]() { return *alias_id; }
    });

    if (refreshAndSelect(alias_node->id)) {
        Q_EMIT userMessage(QStringLiteral("Linked %1 under %2.").arg(source_node->title, parent_node->title));
    }
}

void PromptController::copySelectedPromptBranchUnder(const QString &new_parent_id)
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
        reportError(QStringLiteral("A prompt cannot be copied under itself."));
        return;
    }
    if (isDescendantOf(new_parent_id, selected_prompt_id_)) {
        reportError(QStringLiteral("A prompt cannot be copied under one of its own descendants."));
        return;
    }

    const auto source_node = graph_model_->nodeById(selected_prompt_id_);
    const auto parent_node = graph_model_->nodeById(new_parent_id);
    if (!source_node.has_value() || !parent_node.has_value()) {
        reportError(QStringLiteral("The selected or target prompt no longer exists."));
        return;
    }

    const QString source_id = selected_prompt_id_;
    auto copied_root_id = std::make_shared<QString>();
    QString error_message;
    const auto copied_root = repository_->copySubtree(source_id,
                                                      new_parent_id,
                                                      QStringLiteral("%1 Copy").arg(source_node->title),
                                                      &error_message);
    if (!copied_root.has_value()) {
        reportError(QStringLiteral("Could not copy prompt branch: %1").arg(error_message));
        return;
    }
    *copied_root_id = copied_root->id;

    pushUndoCommand(UndoCommand{
        QStringLiteral("Copy Branch"),
        [this, copied_root_id](QString *error) {
            return !copied_root_id->isEmpty() && repository_->permanentlyRemoveNode(*copied_root_id, error);
        },
        [this, source_id, new_parent_id, source_title = source_node->title, copied_root_id](QString *error) {
            const auto copied = repository_->copySubtree(source_id,
                                                        new_parent_id,
                                                        QStringLiteral("%1 Copy").arg(source_title),
                                                        error);
            if (!copied.has_value()) {
                return false;
            }
            *copied_root_id = copied->id;
            return true;
        },
        [new_parent_id]() { return new_parent_id; },
        [copied_root_id]() { return *copied_root_id; }
    });

    if (refreshAndSelect(copied_root->id)) {
        Q_EMIT userMessage(QStringLiteral("Copied %1 as a branch under %2.").arg(source_node->title, parent_node->title));
    }
}

void PromptController::openOriginalOfSelectedLink()
{
    if (graph_model_ == nullptr || !hasSelection() || !selected_is_linked_prompt_) {
        reportError(QStringLiteral("The selected prompt is not a reference alias."));
        return;
    }
    if (selected_link_broken_ || selected_link_target_id_.isEmpty()) {
        reportError(QStringLiteral("The original prompt for this reference is not available."));
        return;
    }
    if (!graph_model_->nodeById(selected_link_target_id_).has_value()) {
        reportError(QStringLiteral("The original prompt is not visible in the current view."));
        return;
    }
    selectPrompt(selected_link_target_id_);
}

void PromptController::unlinkSelectedPrompt()
{
    if (repository_ == nullptr || graph_model_ == nullptr || !hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }
    const auto node = graph_model_->nodeById(selected_prompt_id_);
    if (!node.has_value() || !node->isLinked()) {
        reportError(QStringLiteral("The selected prompt is not a reference alias."));
        return;
    }

    const QString alias_id = selected_prompt_id_;
    QString error_message;
    if (!repository_->unlinkNode(alias_id, &error_message)) {
        reportError(QStringLiteral("Could not unlink prompt reference: %1").arg(error_message));
        return;
    }

    if (refreshAndSelect(alias_id)) {
        Q_EMIT userMessage(QStringLiteral("Unlinked %1 and materialized the current content.").arg(node->title));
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
    if (graph_model_->isNodeLocked(id)) {
        reportError(QStringLiteral("Locked prompts cannot be moved."));
        return;
    }

    const int bounded_x = std::max(0, x);
    const int bounded_y = std::max(0, y);
    QString error_message;
    const auto before_node = graph_model_->nodeById(id);
    if (!before_node.has_value()) {
        reportError(QStringLiteral("The prompt no longer exists."));
        return;
    }
    if (before_node->map_x == bounded_x && before_node->map_y == bounded_y) {
        graph_model_->moveNode(id, bounded_x, bounded_y);
        return;
    }

    if (!repository_->updateNodeMapPosition(id, bounded_x, bounded_y, &error_message)) {
        reportError(QStringLiteral("Could not save overview position: %1").arg(error_message));
        return;
    }

    pushUndoCommand(UndoCommand{
        QStringLiteral("Move Prompt in Overview"),
        [this, id, old_x = before_node->map_x, old_y = before_node->map_y](QString *error) {
            return repository_->updateNodeMapPosition(id, old_x, old_y, error);
        },
        [this, id, bounded_x, bounded_y](QString *error) {
            return repository_->updateNodeMapPosition(id, bounded_x, bounded_y, error);
        },
        [id]() { return id; },
        [id]() { return id; }
    });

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
    Q_EMIT userMessage(QStringLiteral("Overview layout reset to adaptive alignment."));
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

    PromptNode export_node = *selected_node;
    if (export_node.hasBrokenLink()) {
        reportError(QStringLiteral("Cannot export %1 because its prompt reference is broken.").arg(export_node.title));
        return;
    }
    export_node.body = export_node.effectiveBody();
    export_node.description = export_node.effectiveDescription();
    export_node.tags = export_node.effectiveTags();

    if (normalized_format == QStringLiteral("markdown")) {
        QString error_message;
        if (!PromptMarkdownWorkspace::exportPromptToFile(export_node, path, &error_message)) {
            reportError(QStringLiteral("Could not export Markdown prompt: %1").arg(error_message));
            return;
        }
    } else {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            reportError(QStringLiteral("Could not open export file: %1").arg(file.errorString()));
            return;
        }

        QTextStream stream(&file);
        stream.setEncoding(QStringConverter::Utf8);
        stream << export_node.body;
        stream.flush();

        if (file.error() != QFileDevice::NoError) {
            reportError(QStringLiteral("Could not write export file: %1").arg(file.errorString()));
            return;
        }
    }

    Q_EMIT userMessage(QStringLiteral("Exported %1 to %2.").arg(selected_node->title, path));
}

void PromptController::exportMarkdownLibraryToFolder(const QUrl &folder_url)
{
    if (graph_model_ == nullptr) {
        reportError(QStringLiteral("Prompt model is not initialized."));
        return;
    }
    const QString path = localFolderPathFromUrl(folder_url);
    if (path.isEmpty()) {
        reportError(QStringLiteral("Only local Markdown folder exports are supported."));
        return;
    }

    QString error_message;
    if (!PromptMarkdownWorkspace::exportLibraryToFolder(graph_model_->nodes(), path, &error_message)) {
        reportError(QStringLiteral("Could not export Markdown workspace: %1").arg(error_message));
        return;
    }
    Q_EMIT userMessage(QStringLiteral("Exported Markdown workspace to %1.").arg(path));
}

void PromptController::exportSelectedSubtreeToMarkdownFolder(const QUrl &folder_url)
{
    if (graph_model_ == nullptr || !hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }
    const QString path = localFolderPathFromUrl(folder_url);
    if (path.isEmpty()) {
        reportError(QStringLiteral("Only local Markdown folder exports are supported."));
        return;
    }

    QString error_message;
    if (!PromptMarkdownWorkspace::exportSubtreeToFolder(graph_model_->nodes(), selected_prompt_id_, path, &error_message)) {
        reportError(QStringLiteral("Could not export Markdown subtree: %1").arg(error_message));
        return;
    }
    Q_EMIT userMessage(QStringLiteral("Exported selected subtree to %1.").arg(path));
}

void PromptController::importMarkdownFolderMerge(const QUrl &folder_url)
{
    if (repository_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }
    const QString path = localFolderPathFromUrl(folder_url);
    if (path.isEmpty()) {
        reportError(QStringLiteral("Only local Markdown folder imports are supported."));
        return;
    }

    QString error_message;
    const PromptMarkdownWorkspace::ImportResult result = PromptMarkdownWorkspace::importFolder(
        path, *repository_, PromptMarkdownWorkspace::ImportMode::MergeLibrary, QString(), &error_message);
    if (!error_message.isEmpty()) {
        reportError(QStringLiteral("Could not import Markdown workspace: %1").arg(error_message));
        return;
    }
    if (refreshAndSelect(result.first_created_id)) {
        Q_EMIT userMessage(QStringLiteral("Imported Markdown workspace (%1)." ).arg(importSummaryText(result)));
    }
}

void PromptController::importMarkdownFolderUnderSelected(const QUrl &folder_url)
{
    if (repository_ == nullptr || !hasSelection()) {
        reportError(QStringLiteral("No target prompt is selected."));
        return;
    }
    const QString path = localFolderPathFromUrl(folder_url);
    if (path.isEmpty()) {
        reportError(QStringLiteral("Only local Markdown folder imports are supported."));
        return;
    }

    QString error_message;
    const PromptMarkdownWorkspace::ImportResult result = PromptMarkdownWorkspace::importFolder(
        path, *repository_, PromptMarkdownWorkspace::ImportMode::ImportUnderParent, selected_prompt_id_, &error_message);
    if (!error_message.isEmpty()) {
        reportError(QStringLiteral("Could not import Markdown workspace: %1").arg(error_message));
        return;
    }
    if (refreshAndSelect(result.first_created_id.isEmpty() ? selected_prompt_id_ : result.first_created_id)) {
        Q_EMIT userMessage(QStringLiteral("Imported Markdown workspace under selected prompt (%1)." ).arg(importSummaryText(result)));
    }
}

void PromptController::replaceLibraryWithMarkdownFolder(const QUrl &folder_url)
{
    if (repository_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }
    const QString path = localFolderPathFromUrl(folder_url);
    if (path.isEmpty()) {
        reportError(QStringLiteral("Only local Markdown folder imports are supported."));
        return;
    }

    QString backup_error;
    const QString backup_path = repository_->databasePath() + QStringLiteral(".before-markdown-import");
    if (!repository_->databasePath().isEmpty()) {
        const bool backup_ok = repository_->exportDatabaseToFile(backup_path, &backup_error);
        static_cast<void>(backup_ok);
    }

    QString error_message;
    const PromptMarkdownWorkspace::ImportResult result = PromptMarkdownWorkspace::importFolder(
        path, *repository_, PromptMarkdownWorkspace::ImportMode::ReplaceLibrary, QString(), &error_message);
    if (!error_message.isEmpty()) {
        reportError(QStringLiteral("Could not replace library from Markdown workspace: %1").arg(error_message));
        return;
    }
    clearUndoRedo();
    trash_mode_ = false;
    Q_EMIT trashModeChanged();
    if (refreshAndSelect(result.first_created_id)) {
        Q_EMIT userMessage(QStringLiteral("Replaced library from Markdown workspace (%1). Backup: %2")
                               .arg(importSummaryText(result), backup_path));
    }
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

    const int imported_schema_version = repository_->schemaVersion(&error_message);
    if (imported_schema_version >= 0 && database_schema_version_ != imported_schema_version) {
        database_schema_version_ = imported_schema_version;
        Q_EMIT databaseSchemaVersionChanged();
    }

    clearUndoRedo();
    trash_mode_ = false;
    Q_EMIT trashModeChanged();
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

void PromptController::refreshApproximateMemoryUsage()
{
    const qint64 resident_bytes = currentProcessResidentBytes();
    const QString next_value = resident_bytes <= 0
        ? QStringLiteral("Memory: n/a")
        : QStringLiteral("Memory: ~%1B").arg(formatCompact(resident_bytes));
    if (approximate_memory_usage_ == next_value) {
        return;
    }
    approximate_memory_usage_ = next_value;
    Q_EMIT approximateMemoryUsageChanged();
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

    QString compose_error;
    const auto text = composePromptBodies(selected_nodes, &compose_error);
    if (!text.has_value()) {
        reportError(compose_error.isEmpty() ? QStringLiteral("Could not assemble selected prompt parts.") : compose_error);
        return;
    }
    if (copyTextToClipboard(*text, QStringLiteral("Copied %1 selected prompt parts to clipboard.").arg(selected_nodes.size()))) {
        QString usage_error;
        for (const PromptNode &node : selected_nodes) {
            const bool recorded = repository_ != nullptr
                                  && repository_->recordPromptUsageEvent(node.id,
                                                                         QStringLiteral("copy_custom"),
                                                                         node.effectiveBody().size(),
                                                                         std::max(1, static_cast<int>((node.effectiveBody().size() + 3) / 4)),
                                                                         &usage_error);
            static_cast<void>(recorded);
        }
    }
}

QVariantList PromptController::selectedPromptRevisions() const
{
    QVariantList items;
    if (repository_ == nullptr || selected_prompt_id_.isEmpty()) {
        return items;
    }

    QString error_message;
    const QVector<PromptRevision> revisions = repository_->loadRevisions(selected_prompt_id_, &error_message);
    if (!error_message.isEmpty()) {
        return items;
    }

    items.reserve(revisions.size());
    for (const PromptRevision &revision : revisions) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), revision.id);
        item.insert(QStringLiteral("promptId"), revision.prompt_id);
        item.insert(QStringLiteral("title"), revision.title);
        item.insert(QStringLiteral("createdAt"), revision.created_at);
        item.insert(QStringLiteral("changeSummary"), revision.change_summary);
        item.insert(QStringLiteral("bodyPreview"), bodyPreview(revision.body));
        item.insert(QStringLiteral("tags"), revision.tags);
        items.push_back(item);
    }
    return items;
}

QVariantMap PromptController::revisionDetails(const QString &revision_id) const
{
    QVariantMap details;
    if (repository_ == nullptr || revision_id.isEmpty()) {
        return details;
    }

    QString error_message;
    const auto revision = repository_->loadRevision(revision_id, &error_message);
    if (!revision.has_value()) {
        return details;
    }

    details.insert(QStringLiteral("id"), revision->id);
    details.insert(QStringLiteral("promptId"), revision->prompt_id);
    details.insert(QStringLiteral("title"), revision->title);
    details.insert(QStringLiteral("body"), revision->body);
    details.insert(QStringLiteral("description"), revision->description);
    details.insert(QStringLiteral("tags"), revision->tags);
    details.insert(QStringLiteral("createdAt"), revision->created_at);
    details.insert(QStringLiteral("changeSummary"), revision->change_summary);
    return details;
}

QVariantMap PromptController::libraryGlobalStats() const
{
    QVariantMap stats;
    stats.insert(QStringLiteral("promptCount"), promptCount());
    stats.insert(QStringLiteral("trashCount"), trashCount());
    stats.insert(QStringLiteral("totalCharacters"), 0);
    stats.insert(QStringLiteral("totalEstimatedTokens"), 0);
    stats.insert(QStringLiteral("usageEventCount"), 0);
    stats.insert(QStringLiteral("usageCharacters"), 0);
    stats.insert(QStringLiteral("usageEstimatedTokens"), 0);

    if (repository_ == nullptr) {
        return stats;
    }

    QString error_message;
    const QVariantMap library_stats = repository_->loadLibraryContentStats(&error_message);
    if (error_message.isEmpty()) {
        stats.insert(QStringLiteral("promptCount"), library_stats.value(QStringLiteral("promptCount")).toLongLong());
        stats.insert(QStringLiteral("totalCharacters"), library_stats.value(QStringLiteral("totalCharacters")).toLongLong());
        stats.insert(QStringLiteral("totalEstimatedTokens"), library_stats.value(QStringLiteral("totalEstimatedTokens")).toLongLong());
    }

    error_message.clear();
    const QVariantMap usage_stats = repository_->loadGlobalUsageStats(&error_message);
    if (error_message.isEmpty()) {
        stats.insert(QStringLiteral("usageEventCount"), usage_stats.value(QStringLiteral("eventCount")).toLongLong());
        stats.insert(QStringLiteral("usageCharacters"), usage_stats.value(QStringLiteral("copiedCharacters")).toLongLong());
        stats.insert(QStringLiteral("usageEstimatedTokens"), usage_stats.value(QStringLiteral("copiedEstimatedTokens")).toLongLong());
    }
    return stats;
}

QVariantList PromptController::libraryPopularPrompts(int limit) const
{
    if (repository_ == nullptr) {
        return {};
    }
    QString error_message;
    return repository_->loadPopularPromptStats(limit, &error_message);
}

QVariantList PromptController::libraryTreeStats() const
{
    QVariantList result;
    if (repository_ == nullptr) {
        return result;
    }

    QString error_message;
    const QVector<PromptNode> nodes = repository_->loadNodes(&error_message);
    if (!error_message.isEmpty() || nodes.isEmpty()) {
        return result;
    }

    QHash<QString, PromptNode> by_id;
    QHash<QString, QVector<QString>> children_by_parent;
    by_id.reserve(nodes.size());
    children_by_parent.reserve(nodes.size());
    for (const PromptNode &node : nodes) {
        by_id.insert(node.id, node);
        children_by_parent[node.parent_id].push_back(node.id);
    }

    const QVariantList popular = libraryPopularPrompts(100);
    QHash<QString, qint64> usage_by_id;
    usage_by_id.reserve(popular.size());
    for (const QVariant &entry : popular) {
        const QVariantMap map = entry.toMap();
        usage_by_id.insert(map.value(QStringLiteral("id")).toString(),
                           map.value(QStringLiteral("uses")).toLongLong());
    }

    const QVector<QString> roots = children_by_parent.value(QString());
    for (const QString &root_id : roots) {
        const PromptNode root = by_id.value(root_id);
        qint64 node_count = 0;
        qint64 char_count = 0;
        qint64 estimated_tokens = 0;
        qint64 usage_count = 0;

        QVector<QString> stack;
        stack.push_back(root_id);
        while (!stack.isEmpty()) {
            const QString current_id = stack.takeLast();
            const auto current_it = by_id.constFind(current_id);
            if (current_it == by_id.cend()) {
                continue;
            }
            const PromptNode &node = current_it.value();
            ++node_count;
            const int chars = node.effectiveBody().size();
            char_count += chars;
            estimated_tokens += std::max(1, (chars + 3) / 4);
            usage_count += usage_by_id.value(node.id, 0);
            for (const QString &child_id : children_by_parent.value(node.id)) {
                stack.push_back(child_id);
            }
        }

        QVariantMap item;
        item.insert(QStringLiteral("id"), root.id);
        item.insert(QStringLiteral("title"), root.title);
        item.insert(QStringLiteral("nodeCount"), node_count);
        item.insert(QStringLiteral("characters"), char_count);
        item.insert(QStringLiteral("estimatedTokens"), estimated_tokens);
        item.insert(QStringLiteral("uses"), usage_count);
        result.push_back(item);
    }

    std::sort(result.begin(), result.end(), [](const QVariant &left, const QVariant &right) {
        const QVariantMap lhs = left.toMap();
        const QVariantMap rhs = right.toMap();
        const qint64 lhs_uses = lhs.value(QStringLiteral("uses")).toLongLong();
        const qint64 rhs_uses = rhs.value(QStringLiteral("uses")).toLongLong();
        if (lhs_uses != rhs_uses) {
            return lhs_uses > rhs_uses;
        }
        return lhs.value(QStringLiteral("title")).toString().localeAwareCompare(rhs.value(QStringLiteral("title")).toString()) < 0;
    });
    return result;
}

QVariantList PromptController::libraryTimelineStats(const QString &bucket, int limit) const
{
    if (repository_ == nullptr) {
        return {};
    }
    QString error_message;
    return repository_->loadUsageTimelineStats(bucket, limit, &error_message);
}

void PromptController::restoreRevision(const QString &revision_id)
{
    if (repository_ == nullptr || graph_model_ == nullptr || revision_id.isEmpty()) {
        reportError(QStringLiteral("No revision is selected."));
        return;
    }

    QString error_message;
    const auto revision = repository_->loadRevision(revision_id, &error_message);
    if (!revision.has_value()) {
        reportError(QStringLiteral("Could not load revision: %1").arg(error_message));
        return;
    }

    const auto before = graph_model_->nodeById(revision->prompt_id);
    if (!before.has_value()) {
        reportError(QStringLiteral("The prompt for this revision is not currently available."));
        return;
    }

    if (!repository_->restoreRevision(revision_id, &error_message)) {
        reportError(QStringLiteral("Could not restore revision: %1").arg(error_message));
        return;
    }

    const PromptNode previous_node = *before;
    const QString restored_prompt_id = revision->prompt_id;
    pushUndoCommand(UndoCommand{
        QStringLiteral("Restore Revision"),
        [this, previous_node](QString *error) {
            return repository_->updateNode(previous_node.id,
                                           previous_node.title,
                                           previous_node.body,
                                           previous_node.description,
                                           previous_node.tags,
                                           error);
        },
        [this, revision_id](QString *error) { return repository_->restoreRevision(revision_id, error); },
        [restored_prompt_id]() { return restored_prompt_id; },
        [restored_prompt_id]() { return restored_prompt_id; }
    });

    if (refreshAndSelect(restored_prompt_id)) {
        Q_EMIT revisionHistoryChanged();
        Q_EMIT userMessage(QStringLiteral("Restored revision for %1.").arg(selected_title_));
    }
}


void PromptController::setTagFilter(const QString &tag_name)
{
    const QString normalized = normalizeTagFilterName(tag_name);
    if (tag_filter_ == normalized) {
        return;
    }

    tag_filter_ = normalized;
    if (graph_model_ != nullptr) {
        graph_model_->setTagFilter(tag_filter_);
        const QString selected_id = graph_model_->selectedPromptId();
        bool selected_visible = selected_id.isEmpty();
        const int row_count = graph_model_->rowCount();
        for (int row = 0; row < row_count; ++row) {
            const QModelIndex index = graph_model_->index(row, 0);
            if (graph_model_->data(index, PromptGraphModel::NodeIdRole).toString() == selected_id) {
                selected_visible = true;
                break;
            }
        }
        if (!selected_visible) {
            const auto first_node = graph_model_->firstVisibleNode();
            graph_model_->selectPrompt(first_node.has_value() ? first_node->id : QString());
        }
        updateSelectionFromModel();
    }
    Q_EMIT tagFilterChanged();
}

void PromptController::clearTagFilter()
{
    setTagFilter(QString());
}

void PromptController::renameTag(const QString &old_name, const QString &new_name)
{
    if (repository_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }

    const QString previous_filter = tag_filter_;
    QString error_message;
    if (!repository_->renameTag(old_name, new_name, &error_message)) {
        reportError(QStringLiteral("Could not rename tag: %1").arg(error_message));
        return;
    }

    clearUndoRedo();
    refreshTags();
    const QString normalized_new = normalizeTagFilterName(new_name);
    if (previous_filter.compare(normalizeTagFilterName(old_name), Qt::CaseInsensitive) == 0) {
        setTagFilter(normalized_new);
    }
    const bool refreshed = refreshAndSelect(selected_prompt_id_);
    static_cast<void>(refreshed);
    Q_EMIT userMessage(QStringLiteral("Renamed tag %1 to %2.").arg(old_name.trimmed(), normalized_new));
}

void PromptController::mergeTags(const QString &source_name, const QString &target_name)
{
    if (repository_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }

    const QString previous_filter = tag_filter_;
    QString error_message;
    if (!repository_->mergeTags(source_name, target_name, &error_message)) {
        reportError(QStringLiteral("Could not merge tags: %1").arg(error_message));
        return;
    }

    clearUndoRedo();
    refreshTags();
    if (previous_filter.compare(normalizeTagFilterName(source_name), Qt::CaseInsensitive) == 0) {
        setTagFilter(normalizeTagFilterName(target_name));
    }
    const bool refreshed = refreshAndSelect(selected_prompt_id_);
    static_cast<void>(refreshed);
    Q_EMIT userMessage(QStringLiteral("Merged tag %1 into %2.").arg(source_name.trimmed(), target_name.trimmed()));
}

void PromptController::deleteTag(const QString &tag_name)
{
    if (repository_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return;
    }

    QString error_message;
    if (!repository_->deleteTag(tag_name, &error_message)) {
        reportError(QStringLiteral("Could not delete tag: %1").arg(error_message));
        return;
    }

    clearUndoRedo();
    if (tag_filter_.compare(normalizeTagFilterName(tag_name), Qt::CaseInsensitive) == 0) {
        setTagFilter(QString());
    }
    refreshTags();
    const bool refreshed = refreshAndSelect(selected_prompt_id_);
    static_cast<void>(refreshed);
    Q_EMIT userMessage(QStringLiteral("Deleted tag %1 from prompts.").arg(tag_name.trimmed()));
}


QVariantList PromptController::commandPaletteCommands() const
{
    return PromptCommandRegistry::toVariantList(hasSelection(), trash_mode_);
}

QVariantList PromptController::promptPaletteItems() const
{
    QVariantList items;
    if (graph_model_ == nullptr) {
        return items;
    }

    const QVector<PromptNode> nodes = graph_model_->nodes();
    items.reserve(nodes.size());
    for (const PromptNode &node : nodes) {
        const QVector<PromptNode> chain = promptChainNodes(node.id);
        QStringList path_titles;
        path_titles.reserve(chain.size());
        for (const PromptNode &chain_node : chain) {
            path_titles.push_back(chain_node.title);
        }

        QVariantMap item;
        item.insert(QStringLiteral("id"), node.id);
        item.insert(QStringLiteral("title"), node.title);
        item.insert(QStringLiteral("path"), path_titles.join(QStringLiteral(" > ")));
        item.insert(QStringLiteral("tags"), node.effectiveTags());
        item.insert(QStringLiteral("description"), node.effectiveDescription());
        item.insert(QStringLiteral("body"), node.effectiveBody().left(240));
        item.insert(QStringLiteral("isLinked"), node.isLinked());
        item.insert(QStringLiteral("linkTargetId"), node.link_target_id);
        item.insert(QStringLiteral("linkTargetTitle"), node.link_target_title);
        item.insert(QStringLiteral("linkBroken"), node.hasBrokenLink());
        item.insert(QStringLiteral("parentId"), node.parent_id);
        items.push_back(item);
    }
    return items;
}

void PromptController::moveSelectedPromptToRoot()
{
    if (repository_ == nullptr || graph_model_ == nullptr || !hasSelection()) {
        reportError(QStringLiteral("No prompt is selected."));
        return;
    }

    const auto moving_node = graph_model_->nodeById(selected_prompt_id_);
    if (!moving_node.has_value()) {
        reportError(QStringLiteral("The selected prompt no longer exists."));
        return;
    }
    if (graph_model_->isNodeLocked(moving_node->id)) {
        reportError(QStringLiteral("Locked prompts cannot be moved."));
        return;
    }
    if (moving_node->parent_id.isEmpty()) {
        Q_EMIT userMessage(QStringLiteral("%1 is already a root prompt.").arg(moving_node->title));
        return;
    }

    const QString moving_id = selected_prompt_id_;
    const QString old_parent_id = moving_node->parent_id;
    QString error_message;
    if (!repository_->updateNodeParent(moving_id, QString(), &error_message)) {
        reportError(QStringLiteral("Could not move prompt to root: %1").arg(error_message));
        return;
    }

    pushUndoCommand(UndoCommand{
        QStringLiteral("Move Prompt to Root"),
        [this, moving_id, old_parent_id](QString *error) { return repository_->updateNodeParent(moving_id, old_parent_id, error); },
        [this, moving_id](QString *error) { return repository_->updateNodeParent(moving_id, QString(), error); },
        [moving_id]() { return moving_id; },
        [moving_id]() { return moving_id; }
    });

    if (refreshAndSelect(moving_id)) {
        Q_EMIT userMessage(QStringLiteral("Moved %1 to root.").arg(moving_node->title));
    }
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
        item.insert(QStringLiteral("bodyPreview"), bodyPreview(node.effectiveBody()));
        item.insert(QStringLiteral("isLinked"), node.isLinked());
        item.insert(QStringLiteral("linkBroken"), node.hasBrokenLink());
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

    const QString current_search_text = graph_model_->searchText();

    QString error_message;
    const QVector<PromptNode> nodes = trash_mode_ ? repository_->loadTrashedNodes(&error_message) : repository_->loadNodes(&error_message);
    if (!error_message.isEmpty()) {
        reportError(QStringLiteral("Could not load prompts: %1").arg(error_message));
        return false;
    }

    refreshCounts();

    graph_model_->setNodes(nodes);
    if (!current_search_text.isEmpty()) {
        applySearchTextToModel(current_search_text);
    }
    if (tree_model_ != nullptr) {
        tree_model_->setNodes(nodes);
    }

    QString id_to_select = preferred_id.trimmed();
    if (!id_to_select.isEmpty() && !graph_model_->nodeById(id_to_select).has_value()) {
        id_to_select.clear();
    }

    graph_model_->selectPrompt(id_to_select);
    if (tree_model_ != nullptr) {
        tree_model_->selectPrompt(id_to_select);
    }
    updateSelectionFromModel();
    return true;
}

void PromptController::applySearchTextToModel(const QString &search_text)
{
    if (graph_model_ == nullptr) {
        return;
    }

    const QString normalized = search_text.simplified();
    if (normalized.isEmpty()) {
        graph_model_->setSearchTextWithExternalMatches(QString(), QStringList());
        return;
    }

    if (repository_ == nullptr || trash_mode_) {
        graph_model_->setSearchText(normalized);
        return;
    }

    QString availability_error;
    const bool fts_available = repository_->isFullTextSearchAvailable(&availability_error);
    if (!fts_available) {
        if (!availability_error.isEmpty()) {
            reportError(QStringLiteral("Prompt search failed; using local fallback: %1").arg(availability_error));
        }
        graph_model_->setSearchText(normalized);
        return;
    }

    QString error_message;
    const QStringList match_ids = repository_->searchPromptIds(normalized, PromptRepository::SearchBackend::Fts5, &error_message);
    if (!error_message.isEmpty()) {
        reportError(QStringLiteral("Prompt search failed; using local fallback: %1").arg(error_message));
        graph_model_->setSearchText(normalized);
        return;
    }

    graph_model_->setSearchTextWithExternalMatches(normalized, match_ids);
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
        selected_is_linked_prompt_ = false;
        selected_link_target_id_.clear();
        selected_link_target_title_.clear();
        selected_link_broken_ = false;
        if (tree_model_ != nullptr) {
            tree_model_->selectPrompt(QString());
        }
        Q_EMIT selectedPromptChanged();
        Q_EMIT revisionHistoryChanged();
        return;
    }

    selected_prompt_id_ = node->id;
    if (tree_model_ != nullptr) {
        tree_model_->selectPrompt(selected_prompt_id_);
    }
    selected_title_ = node->title;
    selected_body_ = node->effectiveBody();
    selected_description_ = node->effectiveDescription();
    selected_tags_ = node->effectiveTags();
    selected_is_linked_prompt_ = node->isLinked();
    selected_link_target_id_ = node->link_target_id;
    selected_link_target_title_ = node->link_target_title;
    selected_link_broken_ = node->hasBrokenLink();
    Q_EMIT selectedPromptChanged();
    Q_EMIT revisionHistoryChanged();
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

std::optional<QString> PromptController::composePromptBodies(const QVector<PromptNode> &nodes, QString *error_message) const
{
    QStringList parts;
    parts.reserve(nodes.size());

    QSet<QString> visited_effective_prompt_ids;
    for (const PromptNode &node : nodes) {
        if (node.hasBrokenLink()) {
            if (error_message != nullptr) {
                if (node.link_target_missing) {
                    *error_message = QStringLiteral("Prompt reference %1 points to a missing original.").arg(node.title);
                } else {
                    *error_message = QStringLiteral("Prompt reference %1 points to an original in Trash.").arg(node.title);
                }
            }
            return std::nullopt;
        }

        const QString effective_id = node.isLinked() ? node.link_target_id : node.id;
        if (!effective_id.isEmpty() && visited_effective_prompt_ids.contains(effective_id)) {
            if (error_message != nullptr) {
                *error_message = QStringLiteral("Circular or repeated prompt reference detected while assembling %1.").arg(node.title);
            }
            return std::nullopt;
        }
        if (!effective_id.isEmpty()) {
            visited_effective_prompt_ids.insert(effective_id);
        }

        const QString body = node.effectiveBody().trimmed();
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

    if (!node.effectiveTags().trimmed().isEmpty()) {
        lines << QStringLiteral("**Tags:** %1").arg(node.effectiveTags().trimmed());
        lines << QString();
    }

    if (!node.effectiveDescription().trimmed().isEmpty()) {
        lines << QStringLiteral("## Description");
        lines << node.effectiveDescription().trimmed();
        lines << QString();
    }

    lines << QStringLiteral("## Prompt");
    lines << node.effectiveBody();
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

void PromptController::refreshCounts()
{
    if (repository_ == nullptr) {
        return;
    }

    const int old_prompt_count = prompt_count_;
    const int old_trash_count = trash_count_;

    QString error_message;
    const int active_count = repository_->nodeCount(&error_message);
    if (active_count >= 0) {
        prompt_count_ = active_count;
    }
    error_message.clear();
    const int trashed_count = repository_->trashCount(&error_message);
    if (trashed_count >= 0) {
        trash_count_ = trashed_count;
    }

    if (old_prompt_count != prompt_count_) {
        Q_EMIT promptCountChanged();
    }
    if (old_trash_count != trash_count_) {
        Q_EMIT trashCountChanged();
    }

    refreshTags();
}

void PromptController::refreshTags()
{
    if (repository_ == nullptr) {
        return;
    }

    QString error_message;
    const QStringList tags = repository_->loadTagNames(&error_message);
    if (!error_message.isEmpty()) {
        reportError(QStringLiteral("Could not load tags: %1").arg(error_message));
        return;
    }

    if (all_tags_ != tags) {
        all_tags_ = tags;
        Q_EMIT tagsChanged();
    }

    if (!tag_filter_.isEmpty()) {
        const bool filter_exists = std::any_of(all_tags_.cbegin(), all_tags_.cend(), [&](const QString &tag) {
            return tag.compare(tag_filter_, Qt::CaseInsensitive) == 0;
        });
        if (!filter_exists) {
            setTagFilter(QString());
        }
    }
}

void PromptController::pushUndoCommand(UndoCommand command)
{
    undo_stack_.push_back(std::move(command));
    constexpr int kMaxUndoCommands = 100;
    while (undo_stack_.size() > kMaxUndoCommands) {
        undo_stack_.removeFirst();
    }
    redo_stack_.clear();
    Q_EMIT undoRedoChanged();
}

bool PromptController::runUndoCommand(UndoCommand &command, bool redo)
{
    if (repository_ == nullptr) {
        reportError(QStringLiteral("Prompt repository is not initialized."));
        return false;
    }

    QString error_message;
    const bool ok = redo ? command.redo(&error_message) : command.undo(&error_message);
    if (!ok) {
        reportError(QStringLiteral("Could not %1 %2: %3")
                        .arg(redo ? QStringLiteral("redo") : QStringLiteral("undo"),
                             command.text,
                             error_message));
        return false;
    }

    const std::optional<bool> requested_trash_mode = redo ? command.redo_trash_mode : command.undo_trash_mode;
    if (requested_trash_mode.has_value() && trash_mode_ != *requested_trash_mode) {
        trash_mode_ = *requested_trash_mode;
        Q_EMIT trashModeChanged();
    }

    refreshCounts();
    const QString selection = redo ? command.redo_selection() : command.undo_selection();
    const bool refreshed = refreshAndSelect(selection);
    static_cast<void>(refreshed);
    Q_EMIT userMessage(redo ? QStringLiteral("Redid %1.").arg(command.text)
                            : QStringLiteral("Undid %1.").arg(command.text));
    return true;
}

void PromptController::clearUndoRedo()
{
    undo_stack_.clear();
    redo_stack_.clear();
    Q_EMIT undoRedoChanged();
}
