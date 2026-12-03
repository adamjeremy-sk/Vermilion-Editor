// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// At a start, which of the last tabs' files open, which are skipped, and the status line for them.

#include "core/reopen_plan.h"

#include <glib.h>

#include <algorithm>
#include <cstddef>
#include <string>

namespace vermilion {

namespace {

std::string display_path(const std::string& path) {
    g_autofree char* display = g_filename_display_name(path.c_str());
    return std::string(display);
}

} // namespace

ReopenPlan plan_reopen(const LastTabs& tabs,
                       const std::function<PathKind(const std::string&)>& classify) {
    ReopenPlan plan;
    for (std::size_t i = 0; i < tabs.paths.size(); ++i) {
        const std::string& path = tabs.paths[i];
        switch (classify(path)) {
        case PathKind::File:
            if (std::find(plan.paths.begin(), plan.paths.end(), path) == plan.paths.end()) {
                plan.paths.push_back(path);
            }
            if (i == tabs.active) {
                plan.active = path;
            }
            break;
        case PathKind::Missing:
            plan.messages.push_back(missing_no_terminal_message(display_path(path)));
            break;
        case PathKind::Directory:
            plan.messages.push_back(directory_message(display_path(path)));
            break;
        case PathKind::Other:
            plan.messages.push_back(not_regular_message(display_path(path)));
            break;
        }
    }
    if (!plan.active.has_value() && !plan.paths.empty()) {
        plan.active = plan.paths.front();
    }
    return plan;
}

std::string reopen_message(const ReopenPlan& plan) {
    if (plan.messages.empty()) {
        return std::string();
    }
    std::string text = "Not reopened: ";
    for (std::size_t i = 0; i < plan.messages.size(); ++i) {
        if (i != 0) {
            text += "; ";
        }
        text += plan.messages[i];
    }
    return text;
}

} // namespace vermilion
