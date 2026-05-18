#pragma once

#include <QString>

struct PromptNode
{
    QString id;
    QString parent_id;
    QString title;
    QString body;
    QString description;
    QString tags;
    int sort_order = 0;
    int map_x = -1;
    int map_y = -1;
    QString created_at;
    QString updated_at;
    QString deleted_at;
};
