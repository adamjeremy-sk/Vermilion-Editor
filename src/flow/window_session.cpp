// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The order of a window's start and quit: the recovery question, the tabs of the last quit, the
// files of the command line and what is said about them, and the tabs kept at the end.

#include "flow/window_session.h"

#include <glib.h>

#include <utility>

#include "core/editor_program.h"
#include "core/last_tabs.h"
#include "core/log.h"
#include "core/open_queue.h"
#include "core/recovery_blank.h"
#include "core/settings_file.h"

namespace vermilion {

namespace {

// The program's group of state.ini, which holds its tabs.
const char* tabs_group() {
    return program().group.c_str();
}

} // namespace

WindowSession::WindowSession(const DocumentList& list, FileOpener& opener, std::string state_path,
                             Callbacks callbacks)
    : list_(list), opener_(opener), state_path_(std::move(state_path)),
      callbacks_(std::move(callbacks)) {}

void WindowSession::start(bool plain, StartChoice choice) {
    if (started_) {
        return;
    }
    started_ = true;
    reopen_on_start_ = reopens_tabs(program(), choice, plain);
    callbacks_.ask_recovery();
}

void WindowSession::recovery_ended() {
    if (!reopen_on_start_) {
        return;
    }
    reopen_on_start_ = false;
    reopen_last_tabs();
}

// The files do not go on the recent list: they were open, not opened now. One that is gone is told
// of on the status bar once the others are open (end_reopen).
void WindowSession::reopen_last_tabs() {
    SettingsFile state(state_path_);
    state.load();
    reopen_ = plan_reopen(load_last_tabs(state, tabs_group()));
    OpenBatch batch;
    batch.paths = reopen_->paths;
    batch.remember = false;
    batch.kept = true;
    batch.refused = [this](const std::string& path, PathKind kind) {
        if (reopen_) {
            not_reopened(*reopen_, path, kind);
        }
    };
    close_blank_on_open_ = true;
    by_itself_ = true;
    opener_.open_batch(std::move(batch));
}

// Runs at the opener's idle: when the files are open, and again for each one that came late. The
// one that was active is selected, also when it comes late, if the person has done nothing since
// (tab_to_select); any other one opens behind. The person has been in none of these tabs, so
// Rearview Diff has no last tab yet.
void WindowSession::end_reopen() {
    if (!reopen_) {
        return;
    }
    const std::string text = reopen_message(*reopen_);
    reopen_->messages.clear();
    reopen_->over_limit = 0;
    if (!text.empty()) {
        add_pending_message(text);
    }
    std::vector<std::string> waiting;
    for (const OpenQueue::Kept& kept : opener_.kept_waiting()) {
        waiting.push_back(kept.path);
    }
    if (const std::optional<DocumentId> chosen = tab_to_select(*reopen_, list_, waiting)) {
        callbacks_.show_reopened(*chosen);
    }
    if (waiting.empty()) {
        reopen_.reset();
    }
}

void WindowSession::opens_behind() {
    if (!row_front_) {
        row_front_ = list_.active();
    }
}

// The last file comes to the front, as it does after a short row, unless the person has changed the
// text or the tab since. What they have picked in between comes to the front whatever they typed
// before it, if it came at all.
bool WindowSession::end_long_row() {
    const std::optional<DocumentId> front = std::exchange(row_front_, std::nullopt);
    by_itself_ = false;
    const bool typed = std::exchange(typed_in_row_, false);
    const bool chosen = std::exchange(chosen_in_row_, false);
    if (chosen && list_.active() == front) {
        if (const DocumentRecord* last = list_.find_by_path(opener_.last_chosen())) {
            callbacks_.select(last->id);
            return true;
        }
    }
    if (!front) {
        return !typed; // no long row
    }
    const DocumentRecord* record = list_.find(*front);
    if (record == nullptr || list_.active() != front || typed || record->modified) {
        return false;
    }
    if (const DocumentRecord* last = list_.find_by_path(opener_.last_of_long_row())) {
        callbacks_.select(last->id);
    }
    return true;
}

std::vector<DocumentId> WindowSession::tab_order() const {
    std::vector<DocumentId> order;
    for (const DocumentRecord& record : list_.records()) {
        order.push_back(record.id);
    }
    return order;
}

WindowSession::QuitTabs WindowSession::tabs_at_quit() const {
    QuitTabs quit;
    quit.order = tab_order();
    quit.active = list_.active();
    if (reopen_) {
        quit.not_come = active_not_come(*reopen_, list_);
    }
    return quit;
}

// A tab that has not come back yet, since its share does not answer, stays on the list for the next
// start (LB-31), and so do all of them when the window closes before they were reopened (a quit
// while the Compare window shows a recovery copy). A failed write is only logged because the window
// is closing. A program that keeps no tabs writes nothing, so its group of state.ini stays as it
// was.
void WindowSession::remember_tabs(const QuitTabs& quit) {
    if (!program().keeps_tabs) {
        return;
    }
    SettingsFile state(state_path_);
    state.load();
    LastTabs tabs = collect_last_tabs(order_at_quit(quit.order, tab_order()), quit.active, list_);
    for (const OpenQueue::Kept& waiting : opener_.kept_waiting()) {
        keep_waiting_tab(tabs, waiting.batch->paths, waiting.path);
    }
    if (quit.not_come) {
        make_active(tabs, *quit.not_come);
    }
    if (reopen_on_start_) {
        tabs = after_stored_tabs(load_last_tabs(state, tabs_group()), tabs);
    }
    store_last_tabs(tabs, state, tabs_group());
    const Status saved = state.save();
    if (!saved.is_ok()) {
        logging::warning("state: the tabs were not kept: " + saved.error().message);
    }
}

void WindowSession::open_command_line(const std::vector<std::string>& paths,
                                      const std::vector<std::string>& messages, bool remember) {
    std::string text;
    for (const std::string& message : messages) {
        if (!text.empty()) {
            text += "; ";
        }
        text += message;
    }
    if (paths.empty()) {
        if (!text.empty()) {
            callbacks_.message(text);
        }
        return;
    }
    by_itself_ = true;
    // The files open one after the other; the opening and the checking show their own
    // lines, so what was refused waits until the queue is empty.
    if (!text.empty()) {
        add_pending_message(text);
    }
    close_blank_on_open_ = true;
    opener_.open_paths(paths, remember);
}

void WindowSession::add_pending_message(const std::string& text) {
    if (!pending_messages_.empty()) {
        pending_messages_ += "; ";
    }
    pending_messages_ += text;
}

// The first file that opens replaces the blank document of the start, if it is still untouched.
void WindowSession::before_file_opens() {
    if (close_blank_on_open_) {
        close_blank_on_open_ = false;
        close_blank();
    }
}

// A file that somebody chose in this window comes to the front. One that comes by itself does not
// while somebody types, whether it has a tab already or gets one now.
void WindowSession::before_next_file() {
    if (by_itself_ && typed_us_ != 0 && g_get_monotonic_time() - typed_us_ < kTypingUs) {
        typed_in_row_ = true;
        opener_.open_behind();
    }
}

void WindowSession::chosen() {
    if (!opener_.busy()) {
        return;
    }
    chosen_in_row_ = true;
    row_front_ = list_.active();
    if (reopen_) {
        reopen_->active.reset(); // the person has done something since
    }
}

void WindowSession::typed() {
    typed_us_ = g_get_monotonic_time();
    if (opener_.busy()) {
        typed_in_row_ = true;
        chosen_in_row_ = false;
        opener_.open_behind();
    }
}

// The blank document goes on waiting for a file that is late.
void WindowSession::on_opener_idle() {
    if (!opener_.waiting()) {
        close_blank_on_open_ = false;
    }
    if (!end_long_row() && reopen_) {
        reopen_->active.reset(); // they stay where they are
    }
    end_reopen();
    messages_due_ = true;
    show_pending_messages();
}

// A load ends after the queue and shows its own line ("Opened ..."), so what was refused waits
// until no page is loading; the window calls this again after every change of the tabs. The end of
// a load refreshes the window before it shows its line, so the text is shown from the main loop,
// after that line.
void WindowSession::show_pending_messages() {
    if (!messages_due_ || pending_messages_.empty() || messages_timer_.pending()) {
        return;
    }
    for (const DocumentRecord& record : list_.records()) {
        const std::optional<Page> page = callbacks_.page(record.id);
        if (page && page->loading) {
            return;
        }
    }
    messages_timer_.start(0, [this] {
        messages_due_ = false;
        callbacks_.message(pending_messages_);
        pending_messages_.clear();
    });
}

// The blank document of the start is closed once, before the first recovered document is added,
// and only while it is still untouched.
void WindowSession::close_blank() {
    if (!blank_) {
        return;
    }
    const DocumentId id = *blank_;
    blank_.reset();
    const DocumentRecord* record = list_.find(id); // borrowed
    const std::optional<Page> page = callbacks_.page(id);
    if (record != nullptr && page && is_untouched_blank(*record, page->characters)) {
        callbacks_.close(id);
    }
}

} // namespace vermilion
