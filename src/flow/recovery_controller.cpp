// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The recovery timer, the worker thread that writes the copies, and what the tracker asks for.

#include "flow/recovery_controller.h"

#include <algorithm>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <utility>
#include <vector>

#include "core/log.h"
#include "core/save_watch.h"
#include "core/translate.h"
#include "gtkx/soon.h"

namespace vermilion {

namespace {

constexpr const char* kTooLargeMessage = tr_later("Too large for recovery copies");
constexpr const char* kLastCopyMessage = tr_later(
    "Too large for recovery copies: the last one stays, without what is typed from now on");
constexpr const char* kFailedMessage = tr_later("Could not write a recovery copy.");
constexpr const char* kStaysMessage =
    tr_later("Could not delete a recovery copy: it will be offered again at the next start.");
constexpr const char* kWorkingAgainMessage = tr_later("Recovery copies are working again.");

} // namespace

// Where the worker tells a thread that waits for it that it has come so far.
struct RecoveryController::Reached {
    std::mutex mutex;
    std::condition_variable told;
    bool done = false;
};

// One job for the worker: write a copy, or delete one. It goes to the worker thread and comes
// back to the main loop with the outcome filled in.
struct RecoveryController::Task {
    enum class Kind { Write, Remove, Tell }; // Tell: that all before it are done

    Kind kind = Kind::Write;
    std::string id;                   // the recovery id
    RecoveryHeader header;            // Write only
    TextState text;                   // Write only; let go by the worker as soon as it is written
    DocumentId document = 0;          // Write only
    Millis freeze_ms = 0;             // Write only: how long taking the text held the main loop
    std::uint64_t bytes = 0;          // Write only
    std::int64_t worker_us = 0;       // the time the worker spent on the file
    bool ok = false;                  // the worker's result
    std::string error;                // when not ok
    std::function<void()> then;       // a copy for document_at_risk(): called when it has ended
    std::shared_ptr<Reached> reached; // Tell only
    gpointer ticket = nullptr;        // from guard_; it says whether the controller still exists
};

RecoveryController::RecoveryController(const DocumentList& list, const std::string& root,
                                       const std::string& group, Callbacks callbacks,
                                       RecoveryClock* clock)
    : list_(list), callbacks_(std::move(callbacks)), store_(root, group),
      run_(std::make_shared<RecoveryRun>(store_)),
      tracker_(list, [this] { return run_->new_id(); }),
      clock_(clock != nullptr ? clock : &own_clock_) {
    if (store_.folder().empty()) {
        logging::warning("recovery: no usable state folder, crash recovery is off");
        return;
    }
    std::size_t removed = store_.remove_leftovers();
    if (removed > 0) {
        logging::debug("recovery: deleted " + std::to_string(removed) +
                       " leftover temporary files");
    }
    GError* raw = nullptr;
    GThreadPool* pool = g_thread_pool_new(&RecoveryController::run_task, this, 1, TRUE, &raw);
    std::unique_ptr<GError, decltype(&g_error_free)> error(raw, &g_error_free);
    if (pool == nullptr) {
        logging::warning("recovery: no worker thread, crash recovery is off");
        return;
    }
    pool_.reset(pool);
}

RecoveryController::~RecoveryController() {
    disarm();
    pool_.reset();
    // A file that is written in place is in pieces until the save ends. The run goes with the work:
    // until then no other program may take the copies for those of a crash.
    after_saves([store = store_, run = run_, ids = tracker_.copy_ids()] {
        for (const std::string& id : ids) {
            Status status = store.remove(id);
            if (!status.is_ok()) {
                logging::warning("recovery: could not delete a copy: " + status.error().message);
            }
        }
    });
}

std::string RecoveryController::claim(const std::string& recovery_id) {
    return active() ? run_->claim(recovery_id) : recovery_id;
}

bool RecoveryController::adopt(DocumentId id, const std::string& recovery_id,
                               std::optional<CopyVersion> file_version) {
    return active() && tracker_.adopt_copy(id, recovery_id, file_version);
}

void RecoveryController::document_edited(DocumentId id, std::uint64_t chars) {
    if (!active()) { // the text has no copy, as when one cannot be written
        if (writing_said_ == nullptr) {
            say(writing_said_, kFailedMessage);
        }
        return;
    }
    apply(tracker_.note_edit(id, chars, now_ms()));
    arm();
}

// The flag turning on says nothing the edit did not already say (the buffer reports the change
// before the flag); only the flag turning off, a save or an Undo back to the saved text, matters.
void RecoveryController::document_modified(DocumentId id, bool modified) {
    if (modified) {
        return;
    }
    // A document whose file is gone has no unsaved edits, but its text exists nowhere else: it
    // keeps its copy until it is saved, reloaded or closed.
    const DocumentRecord* record = list_.find(id);
    if (record != nullptr && record->deleted_on_disk) {
        return;
    }
    clean(id);
}

void RecoveryController::document_saved(DocumentId id) {
    clean(id);
}

// The save waits for it. A copy that cannot be written does not stop the save, which puts the old
// file back when it fails.
void RecoveryController::document_at_risk(DocumentId id, std::function<void()> go_on) {
    if (!write_apart(id, go_on)) {
        go_on();
    }
}

bool RecoveryController::write_now(std::chrono::milliseconds limit) {
    if (!active()) {
        return true;
    }
    for (const DocumentId id : tracker_.without_copy()) {
        write_apart(id, [] {});
    }
    // One worker does all in order, a copy that it was writing already too.
    auto task = std::make_unique<Task>();
    task->kind = Task::Kind::Tell;
    const auto reached = std::make_shared<Reached>();
    task->reached = reached;
    push(std::move(task));
    std::unique_lock<std::mutex> lock(reached->mutex);
    return reached->told.wait_for(lock, limit, [&reached] { return reached->done; });
}

// A copy outside the schedule; `then` runs when it has ended. False when there is none to write.
bool RecoveryController::write_apart(DocumentId id, std::function<void()> then) {
    std::optional<TextState> text;
    std::optional<RecoveryJob> job;
    if (active() && (text = callbacks_.take_text(id))) {
        job = tracker_.copy_now(id, static_cast<std::uint64_t>(text->bytes()), g_get_real_time());
    }
    if (!job) {
        return false;
    }
    auto task = std::make_unique<Task>();
    task->id = job->recovery_id;
    task->header = job->header;
    task->document = id;
    task->bytes = text->bytes();
    task->text = std::move(*text);
    task->then = std::move(then);
    push(std::move(task));
    return true;
}

void RecoveryController::document_reloading(DocumentId id) {
    clean(id);
}

void RecoveryController::document_synced(DocumentId id, std::optional<CopyVersion> file_version) {
    if (active()) {
        tracker_.set_file_version(id, file_version, now_ms());
        arm();
    }
}

void RecoveryController::document_place(DocumentId id, const FilePlace& place) {
    if (active()) {
        tracker_.set_file_place(id, place);
    }
}

void RecoveryController::document_deleted_on_disk(DocumentId id, std::uint64_t chars) {
    document_edited(id, chars);
}

void RecoveryController::document_closing(DocumentId id) {
    if (!active()) {
        return;
    }
    apply(tracker_.note_closed(id));
    arm();
}

void RecoveryController::clean(DocumentId id) {
    if (!active()) {
        return;
    }
    apply(tracker_.note_clean(id));
    arm();
}

void RecoveryController::apply(const RecoveryEffects& effects) {
    if (effects.delete_id) {
        auto task = std::make_unique<Task>();
        task->kind = Task::Kind::Remove;
        task->id = *effects.delete_id;
        push(std::move(task));
    }
    if (effects.announce_too_large) {
        say(size_said_, effects.last_copy_stays ? kLastCopyMessage : kTooLargeMessage);
    } else if (effects.too_large_over) {
        say(size_said_, nullptr);
    }
    if (effects.announce_failure) {
        say(writing_said_, kFailedMessage);
    } else if (effects.announce_working) {
        say(writing_said_, kWorkingAgainMessage);
    } else if (effects.failure_over) {
        say(writing_said_, nullptr);
    }
}

// What was said last of the same thing is true no more, so it goes: the messages tell how it
// stands, not what has happened. Null when there is nothing to tell.
void RecoveryController::say(const char*& said, const char* now) {
    if (said != nullptr && callbacks_.message_over) {
        callbacks_.message_over(tr(said));
    }
    said = now;
    if (now != nullptr) {
        callbacks_.message(tr(now));
    }
}

Millis RecoveryController::now_ms() const {
    return clock_->now_us() / 1000;
}

// The timer exists only while the tracker has something pending, and is moved only when the time
// it wants has changed (every keystroke comes through here).
void RecoveryController::arm() {
    std::optional<Millis> wake = tracker_.wake_at();
    if (!wake) {
        disarm();
        return;
    }
    if (timer_ != 0 && armed_for_ == wake) {
        return;
    }
    disarm();
    Millis delay = std::max<Millis>(*wake - now_ms(), 0);
    guint ms = static_cast<guint>(std::min<Millis>(delay, std::numeric_limits<guint>::max()));
    timer_ = clock_->start(ms, &RecoveryController::on_timer, guard_.ticket(),
                           &gtkx::AsyncGuard<RecoveryController>::free_ticket);
    armed_for_ = wake;
}

void RecoveryController::disarm() {
    if (timer_ != 0) {
        clock_->stop(timer_);
        timer_ = 0;
    }
    armed_for_.reset();
}

gboolean RecoveryController::on_timer(gpointer ticket) {
    RecoveryController* self = gtkx::AsyncGuard<RecoveryController>::peek(ticket);
    if (self != nullptr) {
        self->timer_ = 0;
        self->armed_for_.reset();
        self->on_wake();
    }
    return G_SOURCE_REMOVE;
}

// The timer fired: copy the document that is due, if one is (the timer may be a millisecond
// early), and set the timer again.
void RecoveryController::on_wake() {
    std::optional<RecoveryJob> job = tracker_.begin_next(now_ms(), g_get_real_time());
    if (job) {
        start_copy(std::move(*job));
    }
    arm();
}

// Takes the text, which is the one step that holds the main loop, and hands the write to the
// worker.
void RecoveryController::start_copy(RecoveryJob job) {
    gint64 started = clock_->now_us();
    std::optional<TextState> text = callbacks_.take_text(job.document);
    Millis freeze_ms = (clock_->now_us() - started) / 1000;
    if (!text) {
        // Every open document has a page, so this does not happen; ending the copy keeps the
        // schedule from stalling if it ever does.
        apply(tracker_.end_copy(now_ms(), 0, true));
        return;
    }
    auto task = std::make_unique<Task>();
    task->kind = Task::Kind::Write;
    task->id = job.recovery_id;
    task->header = job.header;
    task->document = job.document;
    task->freeze_ms = freeze_ms;
    task->bytes = text->bytes();
    task->text = std::move(*text);
    push(std::move(task));
}

// A task that the worker cannot be given is finished at once as a failure.
void RecoveryController::push(std::unique_ptr<Task> task) {
    task->ticket = guard_.ticket();
    GError* raw = nullptr;
    if (g_thread_pool_push(pool_.get(), task.get(), &raw)) {
        task.release();
        return;
    }
    std::unique_ptr<GError, decltype(&g_error_free)> error(raw, &g_error_free);
    task->ok = false;
    task->error = error ? error->message : "the worker did not take the task";
    gtkx::AsyncGuard<RecoveryController>::free_ticket(task->ticket);
    finish(*task);
}

// Runs on the worker thread: the text written out, the file, then back to the main loop.
// Of the controller, whose end waits for the worker, it uses only what never changes (store_) and
// what is made for any thread (run_).
void RecoveryController::run_task(gpointer data, gpointer controller) {
    std::unique_ptr<Task> task(static_cast<Task*>(data));
    auto* self = static_cast<RecoveryController*>(controller);
    const RecoveryStore* files = &self->store_;
    gint64 started = g_get_monotonic_time();
    if (task->kind == Task::Kind::Write) {
        self->run_->hold();
    }
    if (task->kind == Task::Kind::Tell) {
        const std::lock_guard<std::mutex> lock(task->reached->mutex);
        task->reached->done = true;
        task->reached->told.notify_all();
    }
    Status status = task->kind == Task::Kind::Write
                        ? files->write(task->id, task->header, task->text.all())
                    : task->kind == Task::Kind::Remove ? files->remove(task->id)
                                                       : ok_status();
    task->worker_us = g_get_monotonic_time() - started;
    task->ok = status.is_ok();
    if (!task->ok) {
        task->error = status.error().message;
    }
    task->text = {};
    gtkx::run_soon(&RecoveryController::on_task_done, task.release());
}

void RecoveryController::on_task_done(gpointer data) {
    std::unique_ptr<Task> task(static_cast<Task*>(data));
    RecoveryController* self = gtkx::AsyncGuard<RecoveryController>::take(task->ticket);
    if (self != nullptr) {
        self->finish(*task);
    }
}

// Back on the main loop with the outcome of one task. A copy that was written or failed is
// logged (its hold is how the size ceiling is settled), told to the tracker, and the timer is set
// again; a failed delete is only logged.
void RecoveryController::finish(const Task& task) {
    if (task.kind == Task::Kind::Tell) {
        return;
    }
    if (task.kind == Task::Kind::Remove) {
        if (!task.ok) {
            logging::warning("recovery: could not delete a copy: " + task.error);
            callbacks_.message(tr(kStaysMessage));
        }
        return;
    }
    std::string line = "recovery: copy of document " + std::to_string(task.document) + ", " +
                       std::to_string(task.bytes) + " bytes, main loop held " +
                       std::to_string(task.freeze_ms) + " ms, written in " +
                       std::to_string(task.worker_us / 1000) + " ms";
    if (task.ok) {
        logging::debug(line);
    } else {
        logging::warning(line + ", failed: " + task.error);
    }
    if (task.then) {
        task.then();
        return;
    }
    apply(tracker_.end_copy(now_ms(), task.freeze_ms, task.ok));
    arm();
}

} // namespace vermilion
