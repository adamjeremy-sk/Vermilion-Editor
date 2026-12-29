// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// without_own_names(): each file of the launch looked at, refused or named anew.

#include "ui/own_names.h"

#include <glib.h>

#include <optional>
#include <string>
#include <vector>

#include "core/early_option.h"
#include "core/launch_arguments.h"
#include "core/own_name.h"
#include "core/terminal_text.h"
#include "gtkx/string.h"
#include "ui/command_line.h"

namespace vermilion::ui {

namespace {

// Why it cannot be opened, or nothing.
std::string refusal(const std::string& name, const OwnName& own) {
    if (!own.path.empty()) {
        return std::string();
    }
    switch (own.kind) {
    case PathKind::Directory:
        return directory_message(name);
    case PathKind::Other:
        return not_regular_message(name);
    case PathKind::File:
    case PathKind::Missing:
        break;
    }
    return missing_no_terminal_message(name);
}

} // namespace

AskedLaunch without_own_names(int argc, const char* const* argv) {
    AskedLaunch launch;
    for (int i = 0; argv != nullptr && i < argc && argv[i] != nullptr; ++i) {
        launch.arguments.emplace_back(argv[i]);
    }
    const LaunchArguments given = split_launch_arguments(argc, argv);
    const std::vector<ArgumentFile> files =
        argument_files(given.files, gtkx::take_string(g_get_current_dir()));
    std::vector<std::string> names;
    bool changed = false;
    for (std::size_t i = 0; i < files.size(); ++i) {
        if (!files[i].path || !is_own_name(*files[i].path)) {
            names.push_back(given.files[i]);
            continue;
        }
        changed = true;
        const OwnName own = look_at_own_name(*files[i].path);
        const std::string message = refusal(files[i].name, own);
        if (message.empty()) {
            names.push_back(own.path);
        } else {
            g_printerr("%s\n", terminal_text(message).c_str());
            launch.failed = true;
        }
    }
    if (!changed) {
        return launch;
    }
    launch.arguments.resize(1);
    if (given.diff) {
        launch.arguments.emplace_back(kDiffOption);
    }
    launch.arguments.emplace_back(kEndOfOptions);
    launch.arguments.insert(launch.arguments.end(), names.begin(), names.end());
    launch.ends = names.empty() || (given.diff && launch.failed);
    return launch;
}

} // namespace vermilion::ui
