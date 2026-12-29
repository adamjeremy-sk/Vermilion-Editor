// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// ask_about_missing(): the names looked at, the questions of CreateQuestions, the files made.

#include "ui/ask_missing.h"

#include <gtk/gtk.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "core/create_questions.h"
#include "core/early_option.h"
#include "core/editor_program.h"
#include "core/file_rewrite.h"
#include "core/launch_arguments.h"
#include "core/open_arguments.h"
#include "core/open_messages.h"
#include "core/shown_name.h"
#include "core/terminal_text.h"
#include "core/translate.h"
#include "flow/argument_looks.h"
#include "gtkx/object_ptr.h"
#include "gtkx/string.h"
#include "ui/command_line.h"

namespace vermilion::ui {

namespace {

// A job in the background that reads its terminal is stopped by the system.
bool can_ask() {
    return isatty(STDIN_FILENO) == 1 && isatty(STDOUT_FILENO) == 1 &&
           tcgetpgrp(STDIN_FILENO) == getpgrp();
}

// Whether an editor of this ID runs in the session.
bool runs_already(const std::string& application_id) {
    auto bus = gtkx::ObjectPtr<GDBusConnection>::adopt(
        g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr));
    if (!bus) {
        return false;
    }
    constexpr int kWaitMs = 1000;
    GVariant* answer = g_dbus_connection_call_sync(
        bus.get(), "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
        "NameHasOwner", g_variant_new("(s)", application_id.c_str()), G_VARIANT_TYPE("(b)"),
        G_DBUS_CALL_FLAGS_NONE, kWaitMs, nullptr, nullptr);
    if (answer == nullptr) {
        return false;
    }
    gboolean owned = FALSE;
    g_variant_get(answer, "(b)", &owned);
    g_variant_unref(answer);
    return owned != FALSE;
}

std::vector<ArgumentFile> resolved(const std::vector<std::string>& names) {
    return argument_files(names, gtkx::take_string(g_get_current_dir()));
}

void say_failed(const std::string& name, const std::string& reason) {
    const std::string line =
        fill(tr("Could not create {path}: {reason}"), {{"path", name}, {"reason", reason}});
    g_printerr("%s\n", terminal_text(line).c_str());
}

// The names that do not exist. One on a share that does not answer is not among them.
std::vector<MissingFile> missing_of(const std::vector<ArgumentFile>& files) {
    std::unique_ptr<GMainLoop, decltype(&g_main_loop_unref)> loop(g_main_loop_new(nullptr, FALSE),
                                                                  &g_main_loop_unref);
    const auto end = [&loop] { g_main_loop_quit(loop.get()); };
    ArgumentLooks looks(files, CommandLineHandler::kSilentLaunchMs,
                        ArgumentLooks::Callbacks{end, end});
    looks.start();
    g_main_loop_run(loop.get());
    std::vector<MissingFile> missing = make_open_request(looks.arguments(), looks.looks()).missing;
    // "notes/" is the name of a folder: no file is made for it, and the editor says that it is not
    // there.
    missing.erase(std::remove_if(missing.begin(), missing.end(),
                                 [](const MissingFile& file) { return file.path.back() == '/'; }),
                  missing.end());
    // Yes makes the file that a link leads to, which its name does not tell.
    for (MissingFile& file : missing) {
        const Result<std::string> end = link_target(file.path);
        file.made = end ? end.value() : file.path;
        if (end && g_file_test(file.path.c_str(), G_FILE_TEST_IS_SYMLINK) != FALSE) {
            file.leads_to = shown_path(end.value());
        }
    }
    return missing;
}

// One line of standard input, or nothing at its end (Ctrl+D).
std::optional<std::string> read_line() {
    char* line = nullptr;
    std::size_t room = 0;
    const ssize_t length = ::getline(&line, &room, stdin);
    std::unique_ptr<char, decltype(&std::free)> owned(line, &std::free);
    if (length < 0) {
        return std::nullopt;
    }
    return std::string(line, static_cast<std::size_t>(length));
}

// Links are followed.
bool is_there(const std::string& path) {
    return g_file_test(path.c_str(), G_FILE_TEST_EXISTS) != FALSE;
}

// Makes the file that the question was about: a link that has come since, or leads elsewhere now,
// makes no other one. One that somebody else has made in the meantime is as good: it opens.
bool create(const MissingFile& missing) {
    const Result<std::string> end = link_target(missing.path);
    if (!end) {
        say_failed(missing.name, end.error().message);
        return false;
    }
    if (is_there(missing.path)) {
        return true;
    }
    if (end.value() != missing.made) {
        say_failed(missing.name, tr("the name leads to another file now"));
        return false;
    }
    auto file = gtkx::ObjectPtr<GFile>::adopt(g_file_new_for_path(missing.made.c_str()));
    GError* raw = nullptr;
    auto stream = gtkx::ObjectPtr<GFileOutputStream>::adopt(
        g_file_create(file.get(), G_FILE_CREATE_NONE, nullptr, &raw));
    std::unique_ptr<GError, decltype(&g_error_free)> error(raw, &g_error_free);
    if (!stream && is_there(missing.path)) {
        return true;
    }
    if (!stream) {
        say_failed(missing.name, error ? error->message : tr("unknown error"));
        return false;
    }
    return g_output_stream_close(G_OUTPUT_STREAM(stream.get()), nullptr, nullptr) != FALSE;
}

// The paths that were asked about and are not there now; `failed` when one could not be created.
std::vector<std::string> ask_all(const std::vector<MissingFile>& missing, bool& failed) {
    CreateQuestions questions(missing);
    for (;;) {
        switch (questions.action()) {
        case QuestionAction::Prompt: {
            if (is_there(questions.current()->path)) {
                questions.found();
                break;
            }
            g_print("%s ", terminal_text(questions.prompt()).c_str());
            const std::optional<std::string> line = read_line();
            questions.answer(line ? std::optional<std::string_view>(*line) : std::nullopt);
            break;
        }
        case QuestionAction::Create: {
            const bool made = create(*questions.current());
            failed = failed || !made;
            questions.created(made);
            break;
        }
        case QuestionAction::Finished: {
            std::vector<std::string> without;
            for (std::size_t i = 0; i < missing.size(); ++i) {
                if (i >= questions.results().size() || !questions.results()[i]) {
                    without.push_back(missing[i].path);
                }
            }
            return without;
        }
        }
    }
}

} // namespace

bool can_show_window(const std::string& application_id) {
    return runs_already(application_id) || gtk_init_check() != FALSE;
}

AskedLaunch ask_about_missing(int argc, const char* const* argv,
                              const std::function<bool()>& can_show) {
    AskedLaunch launch;
    for (int i = 0; argv != nullptr && i < argc && argv[i] != nullptr; ++i) {
        launch.arguments.emplace_back(argv[i]);
    }
    const LaunchArguments given = split_launch_arguments(argc, argv);
    if (given.diff || given.files.empty() || !can_ask()) {
        return launch;
    }
    const std::vector<ArgumentFile> files = resolved(given.files);
    const std::vector<MissingFile> missing = missing_of(files);
    if (missing.empty()) {
        return launch;
    }
    if (!can_show()) {
        const std::string line = fill(tr("{program} cannot open a window: no display answers."),
                                      {{"program", program().name}});
        g_printerr("%s\n", terminal_text(line).c_str());
        launch.ends = true;
        launch.failed = true;
        return launch;
    }
    const std::vector<std::string> without = ask_all(missing, launch.failed);
    launch.arguments.resize(1);
    launch.arguments.emplace_back(kEndOfOptions);
    for (std::size_t i = 0; i < files.size(); ++i) {
        if (!files[i].path ||
            std::find(without.begin(), without.end(), *files[i].path) == without.end()) {
            launch.arguments.push_back(given.files[i]);
        }
    }
    launch.ends = launch.arguments.size() == 2;
    return launch;
}

} // namespace vermilion::ui
