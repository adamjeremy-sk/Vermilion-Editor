// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// ask_about_missing(): the names looked at, the questions of CreateQuestions, the files made.

#include "ui/ask_missing.h"

#include <gio/gio.h>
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
#include "core/file_rewrite.h"
#include "core/launch_arguments.h"
#include "core/open_arguments.h"
#include "core/open_messages.h"
#include "core/shown_name.h"
#include "core/terminal_text.h"
#include "core/translate.h"
#include "ui/argument_looks.h"
#include "ui/command_line.h"
#include "ui/gtkx/object_ptr.h"
#include "ui/gtkx/string.h"

namespace vermilion::ui {

namespace {

// A job in the background that reads its terminal is stopped by the system.
bool can_ask() {
    return isatty(STDIN_FILENO) == 1 && isatty(STDOUT_FILENO) == 1 &&
           tcgetpgrp(STDIN_FILENO) == getpgrp();
}

// Without a display (a plain ssh, a text console) no window comes, so nothing is created for one.
// Wayland's first socket is found without a variable, too.
bool has_display() {
    for (const char* name : {"WAYLAND_DISPLAY", "DISPLAY"}) {
        const char* value = g_getenv(name);
        if (value != nullptr && *value != '\0') {
            return true;
        }
    }
    g_autofree char* socket = g_build_filename(g_get_user_runtime_dir(), "wayland-0", nullptr);
    return g_file_test(socket, G_FILE_TEST_EXISTS) != FALSE;
}

std::vector<ArgumentFile> resolved(const std::vector<std::string>& names) {
    std::vector<ArgumentFile> files;
    for (const std::string& name : names) {
        auto file = gtkx::ObjectPtr<GFile>::adopt(g_file_new_for_commandline_arg(name.c_str()));
        files.push_back(argument_file(name, gtkx::take_string(g_file_get_path(file.get()))));
    }
    return files;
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
    // Yes makes the file that a link leads to, which its name does not tell.
    for (MissingFile& file : missing) {
        const Result<std::string> end = link_target(file.path);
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

// A name can be a link whose file is gone: then that file is made. One that somebody else has made
// since the question is as good: it opens.
bool create(const MissingFile& missing) {
    const Result<std::string> end = link_target(missing.path);
    if (!end) {
        say_failed(missing.name, end.error().message);
        return false;
    }
    auto file = gtkx::ObjectPtr<GFile>::adopt(g_file_new_for_path(end.value().c_str()));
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

AskedLaunch ask_about_missing(int argc, const char* const* argv) {
    AskedLaunch launch;
    for (int i = 0; argv != nullptr && i < argc && argv[i] != nullptr; ++i) {
        launch.arguments.emplace_back(argv[i]);
    }
    const LaunchArguments given = split_launch_arguments(argc, argv);
    if (given.diff || given.files.empty() || !can_ask() || !has_display()) {
        return launch;
    }
    const std::vector<ArgumentFile> files = resolved(given.files);
    const std::vector<MissingFile> missing = missing_of(files);
    if (missing.empty()) {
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
