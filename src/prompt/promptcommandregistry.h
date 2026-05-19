#pragma once

#include <QVariantList>
#include <QVector>
#include <QString>
#include <QStringList>

struct PromptCommandDefinition
{
    QString id;
    QString title;
    QString category;
    QString keywords;
    bool requires_selection = false;
    bool disabled_in_trash = false;
};

class PromptCommandRegistry final
{
public:
    [[nodiscard]] static QVector<PromptCommandDefinition> commands();
    [[nodiscard]] static QVariantList toVariantList(bool has_selection, bool trash_mode);
};
