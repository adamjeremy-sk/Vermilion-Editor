// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Crash recovery while the program runs: copies edited documents on a timer, files off the main
// loop.

#pragma once

#include <glib.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "core/document_list.h"
#include "core/recovery_run.h"
#include "core/recovery_store.h"
#include "core/recovery_tracker.h"
#include "flow/document_observer.h"
#include "flow/recovery_clock.h"
#include "gtkx/async_guard.h"
#include "text/text_state.h"

namespace vermilion {

// Listens to the document tabs (DocumentObserver) and keeps one recovery copy per edited document.
// The decisions are the RecoveryTracker's; this class is the plumbing: a
// timer on the main loop that is armed only while a copy is pending, one worker thread that
// writes and deletes the files in order, and the status messages. It uses GLib and the core only,
// never GTK: the text of a document comes through a callback.
//
// Taking the text is the only part that holds the main loop, and costs next to nothing (TextState);
// its time is logged for every copy (G_MESSAGES_DEBUG=vermilion) and handed to the tracker, which
// backs off in proportion.
class RecoveryController : public DocumentObserver {
public:
    struct Callbacks {
        // The text of the document as it is now, or nothing when it has no page.
        // Called from the main loop, from the timer, once per copy.
        std::function<std::optional<TextState>(DocumentId)> take_text;
        // A line for the status bar's message panel; called from the main loop.
        std::function<void(const std::string&)> message;
        // May be empty. That line is true no more; another may take its place at once.
        std::function<void(const std::string&)> message_over = {};
    };

    // list is borrowed and must outlive this object. root is the folder that holds one subfolder
    // per program (recovery_root of the state folder; tests pass a temporary one) and group the
    // program's (EditorProgram::group). Leftover
    // temporary files of an earlier run are deleted here. When there is no usable folder or no
    // worker thread, active() is false and every call does nothing, but that the first edit is told
    // of as of a copy that cannot be written. clock is for the tests:
    // borrowed, it must outlive this object; without one the time and the timer are GLib's.
    RecoveryController(const DocumentList& list, const std::string& root, const std::string& group,
                       Callbacks callbacks, RecoveryClock* clock = nullptr);

    // Stops the timer, waits until the worker has done every write and delete it was given, and
    // then deletes the copy of every document still open: this is a clean end of the program, so
    // every document has been answered (saved, or closed without saving). A crash never gets here.
    // While a save is still under way the copies stay until it has ended (after_saves()).
    ~RecoveryController() override;

    RecoveryController(const RecoveryController&) = delete;
    RecoveryController& operator=(const RecoveryController&) = delete;

    bool active() const { return pool_ != nullptr; }

    // A copy of a program that has ended is about to be recovered here: it becomes this program's
    // (RecoveryRun::claim), so that no other one offers it again. The id to adopt() it by, or an
    // empty text when another program was first.
    std::string claim(const std::string& recovery_id);

    // The document was recovered from the copy with this id (the start-up question): the
    // controller takes the id over, so the document's next copy replaces that file, and the file
    // is deleted when the document is saved, closed without saving, or at a clean end of the
    // program. file_version is the file time the copy's text was based on (its header). Call it
    // from the main loop, after the document is in the list. True when the id was taken over;
    // false, and nothing changes, when the controller is not active or RecoveryTracker::adopt_copy
    // refuses (an unknown document, an invalid id, a document that already has an id, an id that
    // another document uses): the copy then stays on disk and is offered again at the next start.
    bool adopt(DocumentId id, const std::string& recovery_id,
               std::optional<CopyVersion> file_version);

    // The program is about to be ended from outside: writes every copy that is not written yet, now
    // and not when it is due, and waits for that, at most `limit`. False when it took longer.
    bool write_now(std::chrono::milliseconds limit);

    void document_edited(DocumentId id, std::uint64_t chars) override;
    void document_modified(DocumentId id, bool modified) override;
    void document_saved(DocumentId id) override;
    void document_at_risk(DocumentId id, std::function<void()> go_on) override;
    void document_reloading(DocumentId id) override;
    void document_synced(DocumentId id, std::optional<CopyVersion> file_version) override;
    void document_place(DocumentId id, const FilePlace& place) override;
    void document_deleted_on_disk(DocumentId id, std::uint64_t chars) override;
    void document_closing(DocumentId id) override;

private:
    struct Reached;
    struct Task;

    struct PoolDeleter {
        // Waits for the queued tasks; nothing is dropped.
        void operator()(GThreadPool* pool) const { g_thread_pool_free(pool, FALSE, TRUE); }
    };

    void clean(DocumentId id);
    void apply(const RecoveryEffects& effects);
    void say(const char*& said, const char* now);
    Millis now_ms() const; // the time the schedule is given
    void arm();
    void disarm();
    void on_wake();
    void start_copy(RecoveryJob job);
    void push(std::unique_ptr<Task> task);
    bool write_apart(DocumentId id, std::function<void()> then);
    void finish(const Task& task);

    static gboolean on_timer(gpointer ticket);
    static void run_task(gpointer data, gpointer controller);
    static void on_task_done(gpointer data);

    const DocumentList& list_; // borrowed: a document whose file is gone is never cleaned
    Callbacks callbacks_;
    RecoveryStore store_;
    std::shared_ptr<RecoveryRun> run_; // whose copies the files are; after store_
    RecoveryTracker tracker_;
    std::unique_ptr<GThreadPool, PoolDeleter> pool_; // after store_ and run_: freed first
    RecoveryClock own_clock_;                        // the real one, used unless given another
    RecoveryClock* clock_;                           // own_clock_ or the one given (borrowed)
    guint timer_ = 0;                                // the clock's timer, 0 when not armed
    std::optional<Millis> armed_for_;                // the wake_at() the timer was set for
    // What was said last, while it is true: whether copies can be written, and whether a text is
    // too large for one.
    const char* writing_said_ = nullptr;
    const char* size_said_ = nullptr;
    gtkx::AsyncGuard<RecoveryController> guard_{this}; // last member: it goes first
};

} // namespace vermilion
