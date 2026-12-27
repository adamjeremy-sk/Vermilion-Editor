// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A window's session from its start to its quit: what opens, in which order, and what is kept.

#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/document_list.h"
#include "core/open_arguments.h"
#include "core/reopen_plan.h"
#include "core/start_choice.h"
#include "flow/file_opener.h"
#include "flow/glib_timer.h"

namespace vermilion {

// At a start the question about the recovery copies comes first, then the tabs of the last quit, or
// the files of the command line; the blank document of the start goes when the first of them opens,
// while nobody has touched it. What could not be opened is said once, after the lines of the files
// that could. At a quit the tabs are kept in state.ini, where the program keeps its tabs
// (core/editor_program.h). Main loop only.
class WindowSession {
public:
    struct Page {
        bool loading = false;
        std::uint64_t characters = 0;
    };

    struct Callbacks {
        // Asks about the recovery copies and calls recovery_ended() when that is over, at once when
        // there are none.
        std::function<void()> ask_recovery;
        std::function<void(const std::string&)> message; // a line for the status bar
        // The page of a document; nothing when it has none.
        std::function<std::optional<Page>(DocumentId)> page;
        std::function<void(DocumentId)> close; // closes its tab without asking
        // The tab that was active at the last quit is there: it comes to the front, and the person
        // has been in no other tab yet.
        std::function<void(DocumentId)> show_reopened;
        std::function<void(DocumentId)> select; // brings its tab to the front
    };

    // list and opener are borrowed and must outlive this object. state_path: the state file
    // (default_state_path(); the tests have one of their own).
    WindowSession(const DocumentList& list, FileOpener& opener, std::string state_path,
                  Callbacks callbacks);

    WindowSession(const WindowSession&) = delete;
    WindowSession& operator=(const WindowSession&) = delete;

    // The window opened with this blank document.
    void set_blank(DocumentId id) { blank_ = id; }

    // Once, when the window is shown; a second call does nothing. `plain`: a start without files,
    // the only one at which the tabs of the last quit open, when `choice` (Settings) says so.
    void start(bool plain, StartChoice choice);
    void recovery_ended();

    // Opens the files named on the command line, one after the other, and says what was refused
    // (the messages, joined with "; ") once they are done. With `remember` they go on the recent
    // list as they open.
    void open_command_line(const std::vector<std::string>& paths,
                           const std::vector<std::string>& messages, bool remember);

    // Closes the blank document of the start, if it is still untouched.
    void close_blank();

    // A checked file is about to get its tab. The opener has nothing left to do now
    // (FileOpener::Callbacks::idle).
    void before_file_opens();
    // The next file's turn has come (FileOpener::Callbacks::next).
    void before_next_file();
    // It opens behind, since it is one of a long row (FileOpener::long_row).
    void opens_behind();
    void on_opener_idle();
    // Somebody types in a document. What they type stays there: the files that are being opened
    // then stay behind, and so do those of a launch that comes in the middle of it.
    void typed();
    // Somebody picks files in this window, right before they are given to the opener
    // (OpenBatch::chosen): whatever they typed before, the last of them comes to the front.
    void chosen();
    static constexpr std::int64_t kTypingUs = 1000000; // how long one key counts as typing

    // The tabs changed, or a load ended: what waits to be said may be due.
    void show_pending_messages();

    // The tabs as they are when a quit starts, before its questions select and save them.
    struct QuitTabs {
        std::vector<DocumentId> order;
        std::optional<DocumentId> active;
        std::optional<std::string> not_come; // active_not_come() in core/reopen_plan.h
    };
    QuitTabs tabs_at_quit() const;
    // Keeps them: those of `quit` and the ones that opened since, with the files that the list has
    // for them now.
    void remember_tabs(const QuitTabs& quit);

private:
    void reopen_last_tabs();
    void end_reopen();
    // False when the person has changed the text or the tab since the row became long.
    bool end_long_row();
    void add_pending_message(const std::string& text);
    std::vector<DocumentId> tab_order() const;

    const DocumentList& list_;
    FileOpener& opener_;
    std::string state_path_;
    Callbacks callbacks_;
    std::optional<DocumentId> blank_; // none once it was closed
    // Set by open_command_line() and the reopened tabs, cleared by the first file that opens or
    // when no file is waited for.
    bool close_blank_on_open_ = false;
    std::string pending_messages_; // shown when the queue is empty and no page is loading
    bool messages_due_ = false;    // the queue is empty
    bool started_ = false;
    bool reopen_on_start_ = false; // the tabs open once the recovery question has ended
    // The tabs of the last quit while they open, until the last late one has come.
    std::optional<ReopenPlan> reopen_;
    std::int64_t typed_us_ = 0;           // when, last
    bool typed_in_row_ = false;           // while files were being opened
    bool chosen_in_row_ = false;          // the last thing they did was chosen(), not a key
    bool by_itself_ = false;              // they are a launch's or the last tabs, not chosen here
    std::optional<DocumentId> row_front_; // the tab in front of a long row of files
    GlibTimer messages_timer_;            // shows the pending messages from the main loop
};

} // namespace vermilion
