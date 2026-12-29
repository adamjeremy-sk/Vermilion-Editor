// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Runs saves and the questions around them; their endings are handled from the main loop.

#include "flow/save_controller.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

#include "core/external_messages.h"
#include "core/save_messages.h"
#include "core/shown_name.h"
#include "core/translate.h"
#include "gtkx/soon.h"

namespace vermilion {

namespace {

constexpr int kSave = 0;
constexpr int kCloseWithoutSaving = 1;

void report(const std::function<void(bool)>& done, bool saved) {
    if (done) {
        done(saved);
    }
}

} // namespace

SaveController::SaveController(SaveHost& host, DocumentList& list, Callbacks callbacks,
                               unsigned look_limit_ms)
    : host_(host), list_(list), callbacks_(std::move(callbacks)), look_limit_ms_(look_limit_ms),
      look_limit_(callbacks_.look, look_limit_ms) {}

void SaveController::save(DocumentId id, std::function<void(bool)> done) {
    if (!done && pending_.count(id) != 0) {
        again_.insert(id);
        return;
    }
    save_own(id, false, std::move(done));
}

void SaveController::save_own(DocumentId id, bool anywhere, std::function<void(bool)> done) {
    const DocumentRecord* record = list_.find(id);
    if (record == nullptr || record->read_only) {
        report(done, false);
        return;
    }
    if (record->path.empty()) {
        save_as(id, std::move(done));
        return;
    }
    const std::size_t places = undecided(id);
    if (places > 0) {
        ask_undecided(id, places, anywhere, std::move(done));
        return;
    }
    start(id, record->path, false, anywhere, std::move(done));
}

// Only one Save As dialog is open at a time.
void SaveController::save_as(DocumentId id, std::function<void(bool)> done) {
    const DocumentRecord* record = list_.find(id);
    if (record == nullptr || record->read_only || choosing_ != 0) {
        report(done, false);
        return;
    }
    if (const std::optional<SaveHost::Page> page = host_.page(id); page && page->loading) {
        callbacks_.message(busy_message(record->title)); // another text is about to come
        report(done, false);
        return;
    }
    choosing_ = id;
    choosing_hold_ = list_.hold(id, DocumentList::HoldFor::Question);
    choosing_done_ = std::move(done);
    host_.choose_name(*record, [this, here = std::weak_ptr<char>(here_)](const std::string& path) {
        if (!here.expired()) {
            on_chosen(path);
        }
    });
}

// A dismissed dialog, or a location without a local path, cancels the save (and so a close or
// quit that waits for it).
void SaveController::on_chosen(const std::string& path) {
    const DocumentId id = choosing_;
    std::function<void(bool)> done = std::move(choosing_done_);
    choosing_ = 0;
    choosing_done_ = nullptr;
    const DocumentList::Hold hold = std::move(choosing_hold_); // until save_to() has its own
    if (path.empty()) {
        report(done, false); // may be the end of this object
        return;
    }
    save_to(id, path, std::move(done));
}

// The hold ends when the answer has come; a save that the answer starts has one of its own by the
// time anything else runs. A copy of the function that the host keeps holds nothing.
void SaveController::ask_about(DocumentId id, const OpenQuestion& question,
                               const std::vector<std::string>& buttons,
                               std::function<void(int)> on_answer) {
    const auto hold =
        std::make_shared<DocumentList::Hold>(list_.hold(id, DocumentList::HoldFor::Question));
    host_.ask(question.message, question.detail, buttons,
              [hold, on_answer = std::move(on_answer)](int button) {
                  hold->reset();
                  on_answer(button);
              });
}

// Looked at again and again, since a load, a merge and a name's look end in different places; a
// save under way tells of its end itself (go_on_after_save()).
bool SaveController::wait_until_free(DocumentId id, bool quit) {
    const std::optional<SaveHost::Page> page = host_.page(id);
    const bool working = list_.worked_on(id) && pending_.count(id) == 0;
    if (!page || (!page->loading && !working)) {
        return false;
    }
    if (quit) {
        quit_when_free_ = id;
    } else {
        close_when_free_.insert(id);
    }
    callbacks_.message(busy_message(list_.find(id)->title));
    look_whether_free();
    return true;
}

void SaveController::look_whether_free() {
    constexpr unsigned kAgainMs = 50;
    free_wait_.start(kAgainMs, [this] {
        const auto busy = [this](DocumentId id) {
            const std::optional<SaveHost::Page> page = host_.page(id);
            return page && (page->loading || (list_.worked_on(id) && pending_.count(id) == 0));
        };
        std::vector<DocumentId> closing;
        for (auto one = close_when_free_.begin(); one != close_when_free_.end();) {
            if (busy(*one)) {
                ++one;
                continue;
            }
            closing.push_back(*one);
            one = close_when_free_.erase(one);
        }
        const bool quit = quit_when_free_ && !busy(*quit_when_free_);
        if (quit) {
            quit_when_free_.reset();
        }
        if (quit_when_free_ || !close_when_free_.empty()) {
            look_whether_free();
        }
        for (const DocumentId id : closing) {
            request_close(id);
        }
        if (quit) {
            defer([this] { next_quit_question(); });
        }
    });
}

void SaveController::request_close(DocumentId id) {
    host_.settle_typing(id);
    const DocumentRecord* record = list_.find(id);
    const std::optional<SaveHost::Page> page = host_.page(id);
    if (record == nullptr || !page) {
        return;
    }
    if (pending_.count(id) != 0) {
        close_after_save_.insert(id);
        callbacks_.message(busy_message(record->title));
        return;
    }
    if (page->saving) {
        callbacks_.message(busy_message(record->title));
        return;
    }
    if (!closing_.insert(id).second) {
        return; // the look for this tab is already under way
    }
    look_at(id,
            [this, id](FileLook look) { defer([this, id, look] { continue_close(id, look); }); });
}

// The text in a tab may be all that is left of a file that can no longer be read.
bool SaveController::must_ask(const DocumentRecord& record, FileLook look) {
    return record.needs_save() || (look == FileLook::Unreadable && !record.read_only);
}

// The look ended (from the main loop): the question, worded for what the look found.
void SaveController::continue_close(DocumentId id, FileLook look) {
    closing_.erase(id);
    const DocumentRecord* record = list_.find(id);
    const std::optional<SaveHost::Page> page = host_.page(id);
    if (record == nullptr || !page) {
        return;
    }
    if (pending_.count(id) != 0) {
        close_after_save_.insert(id);
        callbacks_.message(busy_message(record->title));
        return;
    }
    if (page->saving) {
        callbacks_.message(busy_message(record->title));
        return;
    }
    if (list_.asked(id)) {
        return; // a quit has asked about it, or the close was asked for twice
    }
    // A file that nobody has changed goes at once, also while it still loads.
    if ((list_.worked_on(id) || must_ask(*record, look)) && wait_until_free(id, false)) {
        return;
    }
    if (!must_ask(*record, look)) {
        host_.close(id);
        return;
    }
    OpenQuestion question = close_question_for(
        record->title, close_case(record->modified, record->deleted_on_disk, look), undecided(id));
    ask_about(id, question, {tr("Save"), tr("Close Without Saving"), tr("Cancel")},
              [this, id](int button) {
                  if (button == kSave) {
                      save_decided(id, false, [this, id](bool saved) {
                          if (saved) {
                              host_.close(id);
                          }
                      });
                  } else if (button == kCloseWithoutSaving) {
                      host_.close(id);
                  }
              });
}

// Without a look, or when it takes longer than its limit, the answer is Unknown: the usual
// question.
void SaveController::look_at(DocumentId id, std::function<void(FileLook)> done) {
    look_limit_.start(id, std::move(done));
}

// Runs inside the saver's callback chain; closing the tab or the window is safe from the main loop.
void SaveController::on_saved(DocumentId id, DocumentSaver::Outcome outcome,
                              const std::string& error) {
    defer([this, id, outcome, error] { finish(id, outcome, error); });
}

// Whoever saves the text does not want another one in its place any more, whatever was asked for
// before.
void SaveController::want_save(DocumentId id) {
    list_.want_save(id);
    host_.give_up_reopen(id);
}

void SaveController::start(DocumentId id, const std::string& path, bool overwrite_changes,
                           bool anywhere, std::function<void(bool)> done) {
    const DocumentRecord* record = list_.find(id);
    std::optional<SaveHost::Page> page = host_.page(id);
    if (record == nullptr || !page) {
        report(done, false);
        return;
    }
    want_save(id);
    page = host_.page(id);
    // A save that has ended in the page still has its ending here to come (finish()).
    if (page->busy || pending_.count(id) != 0) {
        callbacks_.message(busy_message(record->title));
        report(done, false);
        return;
    }
    pending_[id] = Pending{path, record->format, std::move(done), anywhere,
                           list_.hold(id, DocumentList::HoldFor::Work)};
    host_.save(id, path, record->format, overwrite_changes, anywhere);
    callbacks_.changed();
}

void SaveController::finish(DocumentId id, DocumentSaver::Outcome outcome,
                            const std::string& error) {
    auto it = pending_.find(id);
    if (it == pending_.end()) {
        return;
    }
    Pending pending = std::move(it->second);
    pending_.erase(it);
    const DocumentList::Hold hold = std::move(pending.hold); // a question has its own by the end
    const DocumentRecord* record = list_.find(id);
    callbacks_.changed();
    if (record == nullptr) {
        report(pending.done, false);
        go_on_after_save(id, true); // its tab is closed
        return;
    }
    if (outcome == DocumentSaver::Outcome::ChangedOnDisk) {
        ask_save_anyway(id, pending);
        return;
    }
    if (outcome == DocumentSaver::Outcome::Failed || outcome == DocumentSaver::Outcome::Harmed ||
        outcome == DocumentSaver::Outcome::LeadsElsewhere) {
        tell_failed(id, outcome, error, pending);
        return;
    }
    finish_written(id, outcome, pending);
}

// Nothing is saved. After a write that has left the file in pieces the whole text is in the editor
// alone, and the disk is most likely full: the person is to put it somewhere else first (Adam,
// 2026-12-25), so the message leads to Save As. The bar offers it too for whoever dismisses that.
void SaveController::tell_failed(DocumentId id, DocumentSaver::Outcome outcome,
                                 const std::string& error, const Pending& pending) {
    const DocumentRecord* record = list_.find(id);
    again_.erase(id);
    const std::string title =
        pending.path == record->path ? record->title : shown_basename(pending.path);
    const bool harmed = outcome == DocumentSaver::Outcome::Harmed;
    const OpenQuestion problem = outcome == DocumentSaver::Outcome::LeadsElsewhere
                                     ? leads_elsewhere_error(title, shown_path(error))
                                 : harmed ? half_saved_error(title, error)
                                          : save_error(title, error);
    callbacks_.message(problem.message + ".");
    if (harmed && pending.path == record->path && callbacks_.not_as_saved) {
        callbacks_.not_as_saved(id);
    }
    if (harmed && !quit_asking_) {
        ask_about(id, problem, {tr("Save As")}, [this, id](int /*button*/) { save_as(id); });
    } else {
        callbacks_.error(problem.message, problem.detail);
    }
    report(pending.done, false);
    go_on_after_save(id, false);
}

// The file changed since the document was opened. One question at a time: with a question at quit
// open the save is given up, and the document keeps what it has.
void SaveController::ask_save_anyway(DocumentId id, const Pending& pending) {
    again_.erase(id);
    const OpenQuestion question = changed_on_disk_question(list_.find(id)->title);
    if (quit_asking_) {
        callbacks_.message(question.message);
        report(pending.done, false);
        go_on_after_save(id, false);
        return;
    }
    ++save_anyway_open_;
    save_wait_.stop();
    ask_about(id, question, {tr("Save Anyway"), tr("Cancel")}, [this, id, pending](int button) {
        --save_anyway_open_;
        if (button == 0) {
            start(id, pending.path, true, pending.anywhere, pending.done);
        } else {
            callbacks_.message(std::string()); // "Saving..." is over
            report(pending.done, false);
        }
        if (pending_.count(id) == 0) {
            go_on_after_save(id, false); // nothing is being saved
        } else if (quit_after_saves_) {
            wait_for_saves();
        }
    });
}

// The file is written. The document is the file's from now on also when that holds something else:
// Save Again then goes to it.
void SaveController::finish_written(DocumentId id, DocumentSaver::Outcome outcome,
                                    const Pending& pending) {
    const DocumentRecord* record = list_.find(id);
    const std::optional<SaveHost::Page> page = host_.page(id);
    if (record == nullptr || !page) {
        report(pending.done, false);
        return;
    }
    const bool new_file = pending.path != record->path;
    if (new_file) {
        list_.set_path(id, pending.path, shown_basename(pending.path));
        host_.guess_language(id, pending.path);
    }
    // Written with one line ending; the format itself may have been chosen anew since.
    list_.set_format(id, record->format, false);
    // The page's own flag: the text may have changed since the save ended.
    const bool modified = page->modified;
    list_.set_modified(id, modified);
    host_.refresh_tab(id);
    // By now a late answer may have come, so the page tells, not the outcome.
    const bool saved =
        outcome == DocumentSaver::Outcome::Saved || page->read_back == ReadBack::Same;
    if (saved) {
        host_.hide_banner(id); // whatever it said was about the file before
        callbacks_.message(saved_message(list_.find(id)->title));
    }
    if (new_file && callbacks_.named) {
        callbacks_.named(pending.path);
    }
    callbacks_.changed();
    if (!saved) {
        tell_read_back(id);
    }
    // Typed since, or the file has been deleted in this very moment: neither a tab nor the window
    // goes.
    const DocumentRecord* now = list_.find(id);
    report(pending.done, saved && now != nullptr && !now->needs_save());
    // Asked for during the save, so what was typed since is meant too.
    if (again_.erase(id) != 0 && saved && modified && list_.find(id) != nullptr) {
        save(id);
    }
    go_on_after_save(id, saved);
}

void SaveController::on_read_back_late(DocumentId id) {
    const DocumentRecord* record = list_.find(id);
    const std::optional<SaveHost::Page> page = host_.page(id);
    if (record == nullptr || !page || pending_.count(id) != 0) {
        return; // finish_written() is still to come
    }
    if (page->read_back == ReadBack::Same) {
        host_.hide_banner(id);
        callbacks_.message(saved_message(record->title));
    } else {
        tell_read_back(id);
    }
}

// Why the save of a document whose file is written does not count.
void SaveController::tell_read_back(DocumentId id) {
    const std::string title = list_.find(id)->title;
    const std::optional<SaveHost::Page> page = host_.page(id);
    if (!page || page->read_back != ReadBack::Differs) {
        callbacks_.message(not_read_back_message(title));
        return;
    }
    callbacks_.message(banner_text(BannerKind::NotAsSaved, title));
    if (callbacks_.not_as_saved) {
        callbacks_.not_as_saved(id);
    }
}

// A close or a quit that was asked for while the document saved goes on after a save that went
// well, and is given up after any other, as after a save that the question at a close started.
void SaveController::go_on_after_save(DocumentId id, bool well) {
    if (close_after_save_.erase(id) != 0 && well) {
        defer([this, id] { request_close(id); });
    }
    if (!quit_after_saves_ || (well && (!pending_.empty() || save_anyway_open_ > 0))) {
        return;
    }
    quit_after_saves_ = false;
    save_wait_.stop();
    if (well) {
        defer([this] { next_quit_question(); });
    } else {
        quitting_ = false;
    }
}

// One deferred task per main-loop pass; the next pass is booked before the task runs, because a
// task may destroy this object (the guard then turns the booked pass into nothing).
void SaveController::defer(std::function<void()> work) {
    deferred_.push_back(std::move(work));
    if (!idle_pending_) {
        idle_pending_ = true;
        gtkx::run_soon(&SaveController::run_deferred, guard_.ticket());
    }
}

void SaveController::run_deferred(gpointer ticket) {
    SaveController* self = gtkx::AsyncGuard<SaveController>::take(ticket);
    if (self == nullptr) {
        return;
    }
    self->idle_pending_ = false;
    if (self->deferred_.empty()) {
        return;
    }
    std::function<void()> work = std::move(self->deferred_.front());
    self->deferred_.erase(self->deferred_.begin());
    if (!self->deferred_.empty()) {
        self->idle_pending_ = true;
        gtkx::run_soon(&SaveController::run_deferred, self->guard_.ticket());
    }
    work();
}

} // namespace vermilion
