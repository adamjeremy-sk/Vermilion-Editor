// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The command line of a launch: its files, and the two files of `vermilion --diff`.

#include "ui/command_line.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "core/launch_arguments.h"
#include "core/open_arguments.h"
#include "core/open_messages.h"
#include "core/terminal_text.h"
#include "flow/argument_looks.h"
#include "gtkx/object_ptr.h"
#include "gtkx/string.h"

namespace vermilion::ui {

namespace {

// Prints `text` on the launch's terminal, on standard error when `error` is true, with its control
// characters made visible (core/terminal_text.h; LB-6), then `end` as it is. Every line this file
// prints goes through here, so that no file name reaches the terminal as it was typed.
void print_line(GApplicationCommandLine* cmdline, bool error, const std::string& text,
                const char* end) {
    const std::string line = terminal_text(text) + end;
    if (error) {
        g_application_command_line_printerr(cmdline, "%s", line.c_str());
    } else {
        g_application_command_line_print(cmdline, "%s", line.c_str());
    }
}

// The file names of the launch (split_launch_arguments(), core/launch_arguments.h), in argument
// order, each resolved against the launch's own working folder. A location that is not a local
// file has no path.
std::vector<ArgumentFile> argument_files(GApplicationCommandLine* cmdline) {
    std::vector<ArgumentFile> arguments;
    int argc = 0;
    std::unique_ptr<gchar*, decltype(&g_strfreev)> argv(
        g_application_command_line_get_arguments(cmdline, &argc), &g_strfreev);
    const LaunchArguments launch = split_launch_arguments(argc, argv.get());
    for (const std::string& name : launch.files) {
        if (!is_address(name)) {
            const char* from = g_application_command_line_get_cwd(cmdline); // borrowed
            arguments.push_back(
                argument_file(name, path_of_argument(name, from != nullptr ? from : "")));
            continue;
        }
        auto file = gtkx::ObjectPtr<GFile>::adopt(g_file_new_for_uri(name.c_str()));
        arguments.push_back(argument_file(name, gtkx::take_string(g_file_get_path(file.get()))));
    }
    return arguments;
}

} // namespace

class CommandLineHandler::Launch {
public:
    Launch(CommandLineHandler& owner, GApplicationCommandLine* cmdline)
        : owner_(owner), cmdline_(gtkx::ObjectPtr<GApplicationCommandLine>::ref(cmdline)) {
        g_application_hold(owner_.app_);
    }

    ~Launch() { release(); }

    Launch(const Launch&) = delete;
    Launch& operator=(const Launch&) = delete;

    bool finished() const { return finished_; }

    void start();

private:
    void on_looked();
    void note(const std::string& message);
    void finish(const OpenRequest& request);
    void release();

    CommandLineHandler& owner_;
    gtkx::ObjectPtr<GApplicationCommandLine> cmdline_;
    std::vector<std::string> messages_;
    bool held_ = true;
    bool finished_ = false;
    std::unique_ptr<ArgumentLooks> looks_; // until on_looked(); last, so that no answer comes late
};

void CommandLineHandler::Launch::start() {
    looks_ = std::make_unique<ArgumentLooks>(
        argument_files(cmdline_.get()), kSilentLaunchMs,
        ArgumentLooks::Callbacks{[this] { on_looked(); }, [this] { on_looked(); }});
    looks_->start();
}

// The names have been looked at. A name that does not exist was asked about already, by the command
// itself (ui/ask_missing.h), or there was nobody to ask.
void CommandLineHandler::Launch::on_looked() {
    const OpenRequest request = make_open_request(looks_->arguments(), looks_->looks());
    looks_.reset(); // a late answer is not needed: the opener looks at a silent name itself
    for (const std::string& message : request.messages) {
        note(message);
    }
    for (const MissingFile& missing : request.missing) {
        note(missing_no_terminal_message(missing.name));
    }
    finish(request);
}

void CommandLineHandler::Launch::note(const std::string& message) {
    print_line(cmdline_.get(), true, message, "\n");
    messages_.push_back(message);
}

void CommandLineHandler::Launch::finish(const OpenRequest& request) {
    if (finished_) {
        return;
    }
    finished_ = true;
    Result result;
    result.paths = request.paths;
    result.messages = messages_;
    owner_.done_(result);
    g_application_command_line_set_exit_status(cmdline_.get(), 0);
    // The launching process may end now that the launch is done.
    cmdline_.reset();
    release();
}

void CommandLineHandler::Launch::release() {
    if (held_) {
        held_ = false;
        g_application_release(owner_.app_);
    }
}

// One launch with --diff, until both names have answered.
class CommandLineHandler::Comparison {
public:
    Comparison(CommandLineHandler& owner, GApplicationCommandLine* cmdline)
        : owner_(owner), cmdline_(gtkx::ObjectPtr<GApplicationCommandLine>::ref(cmdline)),
          looks_(argument_files(cmdline), kSilentCompareMs,
                 ArgumentLooks::Callbacks{[this] { on_looked(); }, [this] { on_silent(); }}) {
        g_application_hold(owner_.app_);
        looks_.start();
    }

    ~Comparison() { release(); }

    Comparison(const Comparison&) = delete;
    Comparison& operator=(const Comparison&) = delete;

    bool finished() const { return !held_; }

private:
    void on_silent() { print_line(cmdline_.get(), true, waiting_message(looks_.waiting()), "\n"); }
    void on_looked();
    void release();

    CommandLineHandler& owner_;
    gtkx::ObjectPtr<GApplicationCommandLine> cmdline_;
    bool held_ = true;
    ArgumentLooks looks_; // last, so that no answer comes while the rest goes
};

void CommandLineHandler::Comparison::on_looked() {
    const DiffFiles files = make_diff_files(looks_.arguments(), looks_.looks());
    if (files.messages.empty()) {
        // The launching process waits while a reference on its command line is held.
        auto held = std::make_shared<gtkx::ObjectPtr<GApplicationCommandLine>>(std::move(cmdline_));
        owner_.compare_(files, [held] { held->reset(); });
        release();
        return;
    }
    for (const std::string& message : files.messages) {
        print_line(cmdline_.get(), true, message, "\n");
    }
    g_application_command_line_set_exit_status(cmdline_.get(), 1);
    if (g_application_command_line_get_is_remote(cmdline_.get()) == FALSE) {
        owner_.exit_status_ = 1;
    }
    cmdline_.reset();
    release();
}

void CommandLineHandler::Comparison::release() {
    if (held_) {
        held_ = false;
        g_application_release(owner_.app_);
    }
}

CommandLineHandler::CommandLineHandler(GApplication* app, Done done, Compare compare)
    : app_(app), done_(std::move(done)), compare_(std::move(compare)) {}

CommandLineHandler::~CommandLineHandler() = default;

void CommandLineHandler::drop_finished() {
    const auto finished = [](const auto& launch) { return launch->finished(); };
    launches_.erase(std::remove_if(launches_.begin(), launches_.end(), finished), launches_.end());
    comparisons_.erase(std::remove_if(comparisons_.begin(), comparisons_.end(), finished),
                       comparisons_.end());
}

void CommandLineHandler::handle(GApplicationCommandLine* cmdline) {
    drop_finished();
    launches_.push_back(std::make_unique<Launch>(*this, cmdline));
    launches_.back()->start();
}

void CommandLineHandler::compare(GApplicationCommandLine* cmdline) {
    drop_finished();
    comparisons_.push_back(std::make_unique<Comparison>(*this, cmdline));
}

} // namespace vermilion::ui
