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
    bool is_locked = false;

    QString link_target_id;
    QString link_target_title;
    QString link_target_body;
    QString link_target_description;
    QString link_target_tags;
    bool link_target_deleted = false;
    bool link_target_missing = false;

    [[nodiscard]] bool isLinked() const { return !link_target_id.isEmpty(); }
    [[nodiscard]] bool hasBrokenLink() const { return isLinked() && (link_target_missing || link_target_deleted); }
    [[nodiscard]] QString effectiveBody() const { return isLinked() && !hasBrokenLink() ? link_target_body : body; }
    [[nodiscard]] QString effectiveDescription() const { return isLinked() && !hasBrokenLink() ? link_target_description : description; }
    [[nodiscard]] QString effectiveTags() const { return isLinked() && !hasBrokenLink() ? link_target_tags : tags; }
};
