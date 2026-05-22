#pragma once

#include "prompt/promptgraphmodel.h"
#include "prompt/promptrepository.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVector>
#include <QTimer>

#include <functional>
#include <optional>

class PromptTreeModel;

class PromptController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString selectedPromptId READ selectedPromptId NOTIFY selectedPromptChanged)
    Q_PROPERTY(QString selectedTitle READ selectedTitle NOTIFY selectedPromptChanged)
    Q_PROPERTY(QString selectedBody READ selectedBody NOTIFY selectedPromptChanged)
    Q_PROPERTY(QString selectedDescription READ selectedDescription NOTIFY selectedPromptChanged)
    Q_PROPERTY(QString selectedTags READ selectedTags NOTIFY selectedPromptChanged)
    Q_PROPERTY(bool selectedIsLinkedPrompt READ selectedIsLinkedPrompt NOTIFY selectedPromptChanged)
    Q_PROPERTY(QString selectedLinkTargetId READ selectedLinkTargetId NOTIFY selectedPromptChanged)
    Q_PROPERTY(QString selectedLinkTargetTitle READ selectedLinkTargetTitle NOTIFY selectedPromptChanged)
    Q_PROPERTY(bool selectedLinkBroken READ selectedLinkBroken NOTIFY selectedPromptChanged)
    Q_PROPERTY(QString selectedPromptPath READ selectedPromptPath NOTIFY selectedPromptChanged)
    Q_PROPERTY(int selectedPromptDepth READ selectedPromptDepth NOTIFY selectedPromptChanged)
    Q_PROPERTY(int selectedCharacterCount READ selectedCharacterCount NOTIFY selectedPromptChanged)
    Q_PROPERTY(int selectedWordCount READ selectedWordCount NOTIFY selectedPromptChanged)
    Q_PROPERTY(int selectedEstimatedTokenCount READ selectedEstimatedTokenCount NOTIFY selectedPromptChanged)
    Q_PROPERTY(int selectedTextSizeBytes READ selectedTextSizeBytes NOTIFY selectedPromptChanged)
    Q_PROPERTY(int selectedChainCharacterCount READ selectedChainCharacterCount NOTIFY selectedPromptChanged)
    Q_PROPERTY(int selectedChainWordCount READ selectedChainWordCount NOTIFY selectedPromptChanged)
    Q_PROPERTY(int selectedChainEstimatedTokenCount READ selectedChainEstimatedTokenCount NOTIFY selectedPromptChanged)
    Q_PROPERTY(int selectedChainTextSizeBytes READ selectedChainTextSizeBytes NOTIFY selectedPromptChanged)
    Q_PROPERTY(int selectedParentCount READ selectedParentCount NOTIFY selectedPromptChanged)
    Q_PROPERTY(int selectedDirectChildCount READ selectedDirectChildCount NOTIFY selectedPromptChanged)
    Q_PROPERTY(int selectedNeighborCount READ selectedNeighborCount NOTIFY selectedPromptChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectedPromptChanged)
    Q_PROPERTY(QString databasePath READ databasePath CONSTANT)
    Q_PROPERTY(int promptCount READ promptCount NOTIFY promptCountChanged)
    Q_PROPERTY(int databaseSchemaVersion READ databaseSchemaVersion NOTIFY databaseSchemaVersionChanged)
    Q_PROPERTY(int trashCount READ trashCount NOTIFY trashCountChanged)
    Q_PROPERTY(bool trashMode READ trashMode NOTIFY trashModeChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoRedoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoRedoChanged)
    Q_PROPERTY(QString undoText READ undoText NOTIFY undoRedoChanged)
    Q_PROPERTY(QString redoText READ redoText NOTIFY undoRedoChanged)
    Q_PROPERTY(int selectedRevisionCount READ selectedRevisionCount NOTIFY revisionHistoryChanged)
    Q_PROPERTY(QStringList allTags READ allTags NOTIFY tagsChanged)
    Q_PROPERTY(QString tagFilter READ tagFilter NOTIFY tagFilterChanged)
    Q_PROPERTY(QString approximateMemoryUsage READ approximateMemoryUsage NOTIFY approximateMemoryUsageChanged)

public:
    PromptController(PromptRepository *repository, PromptGraphModel *graph_model, PromptTreeModel *tree_model = nullptr, QObject *parent = nullptr);

    [[nodiscard]] QString selectedPromptId() const;
    [[nodiscard]] QString selectedTitle() const;
    [[nodiscard]] QString selectedBody() const;
    [[nodiscard]] QString selectedDescription() const;
    [[nodiscard]] QString selectedTags() const;
    [[nodiscard]] bool selectedIsLinkedPrompt() const;
    [[nodiscard]] QString selectedLinkTargetId() const;
    [[nodiscard]] QString selectedLinkTargetTitle() const;
    [[nodiscard]] bool selectedLinkBroken() const;
    [[nodiscard]] QString selectedPromptPath() const;
    [[nodiscard]] int selectedPromptDepth() const;
    [[nodiscard]] int selectedCharacterCount() const;
    [[nodiscard]] int selectedWordCount() const;
    [[nodiscard]] int selectedEstimatedTokenCount() const;
    [[nodiscard]] int selectedTextSizeBytes() const;
    [[nodiscard]] int selectedChainCharacterCount() const;
    [[nodiscard]] int selectedChainWordCount() const;
    [[nodiscard]] int selectedChainEstimatedTokenCount() const;
    [[nodiscard]] int selectedChainTextSizeBytes() const;
    [[nodiscard]] int selectedParentCount() const;
    [[nodiscard]] int selectedDirectChildCount() const;
    [[nodiscard]] int selectedNeighborCount() const;
    [[nodiscard]] bool hasSelection() const;
    [[nodiscard]] QString databasePath() const;
    [[nodiscard]] int promptCount() const;
    [[nodiscard]] int databaseSchemaVersion() const;
    [[nodiscard]] int trashCount() const;
    [[nodiscard]] bool trashMode() const;
    [[nodiscard]] bool canUndo() const;
    [[nodiscard]] bool canRedo() const;
    [[nodiscard]] QString undoText() const;
    [[nodiscard]] QString redoText() const;
    [[nodiscard]] int selectedRevisionCount() const;
    [[nodiscard]] QStringList allTags() const;
    [[nodiscard]] QString tagFilter() const;
    [[nodiscard]] QString approximateMemoryUsage() const;

    Q_INVOKABLE bool load();
    Q_INVOKABLE void showLibrary();
    Q_INVOKABLE void showTrash();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void selectPrompt(const QString &id);
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void setSearchText(const QString &search_text);
    Q_INVOKABLE void setSearchMode(int search_mode);
    Q_INVOKABLE void clearSearch();
    Q_INVOKABLE void selectNextSearchResult();
    Q_INVOKABLE void selectPreviousSearchResult();
    Q_INVOKABLE QString createRootPrompt();
    Q_INVOKABLE QString createBranchFromSelected();
    Q_INVOKABLE QString createBranchFromPrompt(const QString &id);
    Q_INVOKABLE void duplicateSelectedPromptAsSibling();
    Q_INVOKABLE void duplicatePromptAsSibling(const QString &id);
    Q_INVOKABLE void saveSelectedPrompt(const QString &title,
                                        const QString &body,
                                        const QString &description,
                                        const QString &tags);
    Q_INVOKABLE void deleteSelectedPrompt();
    Q_INVOKABLE void deletePrompt(const QString &id);
    Q_INVOKABLE void restorePrompt(const QString &id);
    Q_INVOKABLE void permanentlyDeletePrompt(const QString &id);
    Q_INVOKABLE int subtreeCount(const QString &id) const;
    Q_INVOKABLE void copySelectedPromptToClipboard();
    Q_INVOKABLE void copyPromptToClipboard(const QString &id);
    Q_INVOKABLE void copySelectedPromptWithAncestorsToClipboard();
    Q_INVOKABLE void copyPromptWithAncestorsToClipboard(const QString &id);
    Q_INVOKABLE void copySelectedPromptAsMarkdownToClipboard();
    Q_INVOKABLE void copyPromptAsMarkdownToClipboard(const QString &id);
    Q_INVOKABLE void copySelectedPromptPathToClipboard();
    Q_INVOKABLE void copyPromptPathToClipboard(const QString &id);
    Q_INVOKABLE void moveSelectedPromptUnder(const QString &new_parent_id);
    Q_INVOKABLE void linkSelectedPromptBranchUnder(const QString &new_parent_id);
    Q_INVOKABLE void copySelectedPromptBranchUnder(const QString &new_parent_id);
    Q_INVOKABLE void openOriginalOfSelectedLink();
    Q_INVOKABLE void unlinkSelectedPrompt();
    Q_INVOKABLE void movePromptInOverview(const QString &id, int x, int y);
    Q_INVOKABLE void autoAlignOverview();
    Q_INVOKABLE void copyPromptSelectionToClipboard(const QStringList &ids);
    Q_INVOKABLE void exportSelectedPromptToFile(const QUrl &file_url, const QString &format);
    Q_INVOKABLE void exportMarkdownLibraryToFolder(const QUrl &folder_url);
    Q_INVOKABLE void exportSelectedSubtreeToMarkdownFolder(const QUrl &folder_url);
    Q_INVOKABLE void importMarkdownFolderMerge(const QUrl &folder_url);
    Q_INVOKABLE void importMarkdownFolderUnderSelected(const QUrl &folder_url);
    Q_INVOKABLE void replaceLibraryWithMarkdownFolder(const QUrl &folder_url);
    Q_INVOKABLE void exportDatabaseToFile(const QUrl &file_url);
    Q_INVOKABLE void importDatabaseFromFile(const QUrl &file_url);
    Q_INVOKABLE QString compactCount(qint64 value) const;
    Q_INVOKABLE QString compactBytes(qint64 value) const;
    Q_INVOKABLE QVariantList selectedPromptChain() const;
    Q_INVOKABLE QVariantList selectedPromptRevisions() const;
    Q_INVOKABLE QVariantMap revisionDetails(const QString &revision_id) const;
    Q_INVOKABLE void restoreRevision(const QString &revision_id);
    Q_INVOKABLE QVariantMap libraryGlobalStats() const;
    Q_INVOKABLE QVariantList libraryPopularPrompts(int limit = 7) const;
    Q_INVOKABLE QVariantList libraryTreeStats() const;
    Q_INVOKABLE QVariantList libraryTimelineStats(const QString &bucket, int limit = 12) const;
    Q_INVOKABLE void setTagFilter(const QString &tag_name);
    Q_INVOKABLE void clearTagFilter();
    Q_INVOKABLE void renameTag(const QString &old_name, const QString &new_name);
    Q_INVOKABLE void mergeTags(const QString &source_name, const QString &target_name);
    Q_INVOKABLE void deleteTag(const QString &tag_name);
    Q_INVOKABLE QVariantList commandPaletteCommands() const;
    Q_INVOKABLE QVariantList promptPaletteItems() const;
    Q_INVOKABLE void moveSelectedPromptToRoot();

Q_SIGNALS:
    void selectedPromptChanged();
    void promptCountChanged();
    void trashCountChanged();
    void trashModeChanged();
    void databaseSchemaVersionChanged();
    void undoRedoChanged();
    void revisionHistoryChanged();
    void tagsChanged();
    void tagFilterChanged();
    void userMessage(const QString &message);
    void errorOccurred(const QString &message);
    void approximateMemoryUsageChanged();

private:
    [[nodiscard]] bool refreshAndSelect(const QString &preferred_id);
    void refreshCounts();
    void refreshTags();
    void applySearchTextToModel(const QString &search_text);
    void updateSelectionFromModel();
    void reportError(const QString &message);

    [[nodiscard]] QVector<PromptNode> selectedPromptChainNodes() const;
    [[nodiscard]] QVector<PromptNode> promptChainNodes(const QString &id) const;
    [[nodiscard]] bool isDescendantOf(const QString &candidate_id, const QString &ancestor_id) const;
    [[nodiscard]] std::optional<QString> composePromptBodies(const QVector<PromptNode> &nodes, QString *error_message = nullptr) const;
    [[nodiscard]] QString composeMarkdownForNode(const PromptNode &node) const;
    bool copyTextToClipboard(const QString &text, const QString &success_message);
    void refreshApproximateMemoryUsage();

    struct UndoCommand
    {
        QString text;
        std::function<bool(QString *)> undo;
        std::function<bool(QString *)> redo;
        std::function<QString()> undo_selection;
        std::function<QString()> redo_selection;
        std::optional<bool> undo_trash_mode;
        std::optional<bool> redo_trash_mode;
    };

    void pushUndoCommand(UndoCommand command);
    bool runUndoCommand(UndoCommand &command, bool redo);
    void clearUndoRedo();

    PromptRepository *repository_ = nullptr;
    PromptGraphModel *graph_model_ = nullptr;
    PromptTreeModel *tree_model_ = nullptr;
    QString selected_prompt_id_;
    QString selected_title_;
    QString selected_body_;
    QString selected_description_;
    QString selected_tags_;
    bool selected_is_linked_prompt_ = false;
    QString selected_link_target_id_;
    QString selected_link_target_title_;
    bool selected_link_broken_ = false;
    QString approximate_memory_usage_;
    QTimer memory_usage_timer_;
    QStringList all_tags_;
    QString tag_filter_;
    int prompt_count_ = 0;
    int trash_count_ = 0;
    int database_schema_version_ = 0;
    bool trash_mode_ = false;
    QVector<UndoCommand> undo_stack_;
    QVector<UndoCommand> redo_stack_;
};
