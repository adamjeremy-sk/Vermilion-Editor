// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Implementation of --make-default and --revert-default: mimeapps.list edited as text, GIO asked.

#include "core/default_apps.h"

#include <gio/gdesktopappinfo.h>
#include <gio/gio.h>
#include <sys/stat.h>

#include <cerrno>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "core/default_choices.h"
#include "core/default_messages.h"
#include "core/file_rewrite.h"
#include "core/last_tabs.h"
#include "core/make_default.h"
#include "core/path_error.h"
#include "core/regular_file.h"
#include "core/result.h"
#include "core/settings_file.h"
#include "core/translate.h"

namespace vermilion {
namespace {

using AppInfo = std::unique_ptr<GDesktopAppInfo, decltype(&g_object_unref)>;

// The desktop entry of `id`, or null when GIO finds no installed entry (it also hides one whose
// program is not on the PATH).
AppInfo find_app(const std::string& id) {
    return AppInfo(g_desktop_app_info_new(id.c_str()), &g_object_unref);
}

// All of the text of `path`, NUL bytes included: an empty string when the file is missing, `error`
// set and nullopt otherwise.
std::optional<std::string> read_text(const std::string& path, std::string& error) {
    RegularFile file;
    const Status opened = file.open(path);
    if (!opened.is_ok()) {
        struct stat now {};
        if (::stat(path.c_str(), &now) != 0 && errno == ENOENT) {
            return std::string();
        }
        error = opened.error().message + "\n";
        return std::nullopt;
    }
    Result<std::string> text = file.read_all();
    if (!text.is_ok()) {
        error = text.error().message + "\n";
        return std::nullopt;
    }
    return std::move(text).value();
}

// The types of kDefaultTypes whose default GIO now gives as `own_id`.
int defaults_now(const std::string& own_id) {
    int count = 0;
    for (std::string_view type : kDefaultTypes) {
        const std::string name(type);
        g_autoptr(GAppInfo) app = g_app_info_get_default_for_type(name.c_str(), FALSE);
        if (app != nullptr) {
            const char* id = g_app_info_get_id(app);
            if (id != nullptr && std::string_view(id) == own_id) {
                count++;
            }
        }
    }
    return count;
}

// The user's desktop-specific mimeapps.list files (desktop_mimeapps_names()).
std::vector<std::string> desktop_paths() {
    std::vector<std::string> paths;
    const char* desktop = g_getenv("XDG_CURRENT_DESKTOP");
    for (const std::string& name :
         desktop_mimeapps_names(desktop != nullptr ? std::string_view(desktop) : "")) {
        g_autofree char* path = g_build_filename(g_get_user_config_dir(), name.c_str(), nullptr);
        paths.emplace_back(path);
    }
    return paths;
}

// What is wrong with one of the user's lists that is there and no regular file, or an empty text.
// GIO reads them all as soon as it is asked for a program, and waits for ever at a pipe.
std::string odd_list() {
    std::vector<std::string> paths = desktop_paths();
    paths.push_back(user_mimeapps_path());
    for (const std::string& path : paths) {
        struct stat now {};
        if (::stat(path.c_str(), &now) == 0 && !S_ISREG(now.st_mode) && !S_ISDIR(now.st_mode)) {
            return read_error(path, tr(RegularFile::kNotRegularReason)).message + "\n";
        }
    }
    return {};
}

// The choices of the user's desktop-specific mimeapps.list files, in the order
// desktop_mimeapps_names() gives over XDG_CURRENT_DESKTOP; a file that is missing or cannot be read
// gives no choices.
std::vector<DefaultChoices> desktop_lists() {
    std::vector<DefaultChoices> lists;
    for (const std::string& path : desktop_paths()) {
        std::string error;
        const std::optional<std::string> text = read_text(path, error);
        if (text.has_value()) {
            lists.push_back(read_default_choices(*text));
        } else {
            lists.emplace_back();
        }
    }
    return lists;
}

} // namespace

std::string user_mimeapps_path() {
    g_autofree char* path = g_build_filename(g_get_user_config_dir(), "mimeapps.list", nullptr);
    return std::string(path);
}

namespace {

// Another program may write the list while this one works on it: then a try gives nothing, and
// everything is done anew. The last try writes in any case.
Result<bool> write_list(const std::string& path, const std::string& text, const FileMark& seen,
                        bool last) {
    return rewrite_file_as_seen(path, text, last ? FileMark::of(path) : seen);
}

std::optional<DefaultsOutcome> try_make_default(const std::string& own_id, const char* group,
                                                bool last) {
    DefaultsOutcome outcome;
    if (find_app(own_id) == nullptr) {
        outcome.err = not_installed_message(own_id);
        outcome.status = 1;
        return outcome;
    }
    const std::string path = user_mimeapps_path();
    const FileTurn turn(path);
    const FileMark seen = FileMark::of(path);
    std::string error;
    const std::optional<std::string> text = read_text(path, error);
    if (!text.has_value()) {
        outcome.err = error;
        outcome.status = 1;
        return outcome;
    }
    const std::optional<std::string> edited = apply_make_default(*text, own_id);
    if (!edited.has_value()) {
        outcome.err = read_error(path, tr("it is not a valid mimeapps.list")).message + "\n";
        outcome.status = 1;
        return outcome;
    }
    SettingsFile state(default_state_path());
    state.load();
    const PreviousDefaults earlier = load_previous_defaults(state, group);
    const std::string earlier_associations =
        state.get_string(group, kStatePreviousAssociations, std::string());
    const PreviousDefaults record =
        record_before_make_default(earlier, read_default_choices(*text), own_id);
    state.set_string(
        group, kStatePreviousAssociations,
        format_previous_associations(associations_before_make_default(
            *text, own_id, earlier, parse_previous_associations(earlier_associations))));
    store_previous_defaults(record, state, group);
    const Status saved = state.save();
    if (!saved) {
        outcome.err = fill(tr("Could not record your earlier choices: {reason}"),
                           {{"reason", saved.error().message}}) +
                      "\n";
        outcome.status = 1;
        return outcome;
    }
    const int before = defaults_now(own_id);
    if (*edited != *text) {
        g_mkdir_with_parents(g_get_user_config_dir(), 0700);
        const Result<bool> written = write_list(path, *edited, seen, last);
        const auto forget_run = [&] {
            store_previous_defaults(earlier, state, group);
            state.set_string(group, kStatePreviousAssociations, earlier_associations);
            state.save();
        };
        if (!written) {
            forget_run(); // nothing was changed that could be reverted
            outcome.err = write_error(path, written.error().message).message + "\n";
            outcome.status = 1;
            return outcome;
        }
        if (!written.value()) {
            forget_run(); // the record was of a list that is not there any more
            return std::nullopt;
        }
    }
    // GIO is not asked again: it would still answer from the file as it read it.
    const int after = defaults_after_make_default(
        desktop_lists(), own_id, [](const std::string& id) { return find_app(id) != nullptr; });
    outcome.out = make_default_report(before, after, static_cast<int>(kDefaultTypes.size()));
    return outcome;
}

std::optional<DefaultsOutcome> try_revert_default(const std::string& own_id, const char* group,
                                                  bool last) {
    DefaultsOutcome outcome;
    const std::string path = user_mimeapps_path();
    const FileTurn turn(path);
    const FileMark seen = FileMark::of(path);
    std::string error;
    const std::optional<std::string> text = read_text(path, error);
    if (!text.has_value()) {
        outcome.err = error;
        outcome.status = 1;
        return outcome;
    }
    SettingsFile state(default_state_path());
    state.load();
    const PreviousDefaults record = load_previous_defaults(state, group);
    const std::vector<RevertStep> steps =
        plan_revert(record, read_default_choices(*text), own_id,
                    [](const std::string& id) { return find_app(id) != nullptr; });
    const std::optional<std::string> reverted = apply_revert(*text, steps, own_id);
    if (!reverted) { // the record stays: it holds once the list is mended
        outcome.err = read_error(path, tr("it is not a valid mimeapps.list")).message + "\n";
        outcome.status = 1;
        return outcome;
    }
    std::string edited = *reverted;
    edited = restore_associations(edited,
                                  parse_previous_associations(state.get_string(
                                      group, kStatePreviousAssociations, std::string())),
                                  record, own_id)
                 .value_or(edited);
    if (edited != *text) {
        const Result<bool> written = write_list(path, edited, seen, last);
        if (!written) {
            outcome.err = write_error(path, written.error().message).message + "\n";
            outcome.status = 1;
            return outcome;
        }
        if (!written.value()) {
            return std::nullopt;
        }
    }
    int put_back = 0;
    int removed = 0;
    for (const RevertStep& step : steps) {
        if (step.action == RevertStep::Action::PutBack) {
            put_back++;
        } else {
            removed++;
        }
    }
    outcome.out = revert_default_report(put_back, removed);
    // A list that is not there says nothing, and may be put back.
    const bool there = g_file_test(path.c_str(), G_FILE_TEST_EXISTS) != FALSE;
    if (!record.empty() && there) {
        store_previous_defaults(PreviousDefaults{}, state, group);
        state.set_string(group, kStatePreviousAssociations, std::string());
        const Status saved = state.save();
        if (!saved) {
            outcome.err = fill(tr("Could not empty the record of your earlier choices: {reason}"),
                               {{"reason", saved.error().message}}) +
                          "\n";
            outcome.status = 1;
        }
    }
    return outcome;
}

} // namespace

DefaultsOutcome make_default(const std::string& own_id, const char* group) {
    if (const std::string odd = odd_list(); !odd.empty()) {
        return {{}, odd, 1};
    }
    std::optional<DefaultsOutcome> outcome;
    for (int i = 1; !outcome; ++i) {
        outcome = try_make_default(own_id, group, i >= kMostRewrites);
    }
    return *outcome;
}

DefaultsOutcome revert_default(const std::string& own_id, const char* group) {
    if (const std::string odd = odd_list(); !odd.empty()) {
        return {{}, odd, 1};
    }
    std::optional<DefaultsOutcome> outcome;
    for (int i = 1; !outcome; ++i) {
        outcome = try_revert_default(own_id, group, i >= kMostRewrites);
    }
    return *outcome;
}

} // namespace vermilion
