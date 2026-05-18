#pragma once

#include "prompt/promptnode.h"

#include <QString>
#include <QStringList>
#include <QVector>

class PromptRepository;

class PromptMarkdownWorkspace final
{
public:
    enum class ImportMode {
        ReplaceLibrary,
        MergeLibrary,
        ImportUnderParent
    };

    struct ImportResult {
        int created = 0;
        int skipped = 0;
        int conflicts = 0;
        int errors = 0;
        QStringList messages;
        QString first_created_id;
    };

    [[nodiscard]] static bool exportPromptToFile(const PromptNode &node, const QString &file_path, QString *error_message = nullptr);
    [[nodiscard]] static bool exportLibraryToFolder(const QVector<PromptNode> &nodes, const QString &folder_path, QString *error_message = nullptr);
    [[nodiscard]] static bool exportSubtreeToFolder(const QVector<PromptNode> &nodes,
                                                    const QString &root_id,
                                                    const QString &folder_path,
                                                    QString *error_message = nullptr);

    [[nodiscard]] static ImportResult importFolder(const QString &folder_path,
                                                   PromptRepository &repository,
                                                   ImportMode mode,
                                                   const QString &parent_id = QString(),
                                                   QString *error_message = nullptr);
};
