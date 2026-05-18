#pragma once

#include <QString>

struct PromptRevision
{
    QString id;
    QString prompt_id;
    QString title;
    QString body;
    QString description;
    QString tags;
    QString created_at;
    QString change_summary;
};
