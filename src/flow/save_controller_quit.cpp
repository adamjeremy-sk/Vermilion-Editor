// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The questions at a quit: the looks at every file, the saves waited for, one document at a time.

#include <algorithm>
#include <iterator>
#include <utility>

#include "core/external_messages.h"
#include "core/translate.h"
#include "flow/save_controller.h"

namespace vermilion {

namespace {

constexpr int kFirst = 0; // Save, or Wait
constexpr int kCloseWithoutSaving = 1;

} // namespace

void SaveController::ask_before_quit(std::function<void()> quit) {
    if (quitting_ && (quit_saving_ == 0 || pending_.count(quit_saving_) == 0)) {
        return;
    }
    quitting_ = true;
    ++quit_round_;
    quit_saving_ = 0;
    quit_waited_ = false;
    quit_skipped_.clear();
    quit_saved_.clear();
    quit_looks_.clear();
    quit_ = std::move(quit);
    look_at_every_file();
}

void SaveController::look_at_every_file() {
    quit_looks_fresh_ = true;
    std::vector<DocumentId> ids;
    for (const DocumentRecord& record : list_.records()) {
        ids.push_back(record.id);
    }
    for (const DocumentId id : ids) {
        host_.settle_typing(id);
    }
    quit_waiting_ = ids.size();
    if (ids.empty()) {
        next_quit_question();
        return;
    }
    for (DocumentId id : ids) {
        look_at(id, [this, id](FileLook look) { quit_looked(id, look); });
    }
}

// One look at quit answered; when every look has, the questions start from the main loop.
void SaveController::quit_looked(DocumentId id, FileLook look) {
    const auto saved = quit_saved_.find(id);
    const std::optional<SaveHost::Page> page = host_.page(id);
    const bool answered = saved != quit_saved_.end() && page && page->edits == saved->second;
    quit_looks_[id] = answered && look == FileLook::Unreadable ? FileLook::Same : look;
    if (quit_waiting_ > 0) {
        --quit_waiting_;
    }
    if (quit_waiting_ == 0) {
        defer([this] { next_quit_question(); });
    }
}

// What was typed since the answer has not been given up.
bool SaveController::given_up(DocumentId id) const {
    const auto skipped = quit_skipped_.find(id);
    const std::optional<SaveHost::Page> page = host_.page(id);
    return skipped != quit_skipped_.end() && (!page || page->edits == skipped->second);
}

// While "Save Anyway?" is open the wait has no end: the person is answering.
void SaveController::wait_for_saves() {
    quit_after_saves_ = true; // go_on_after_save() comes back to the questions
    quit_looks_fresh_ = false;
    if (save_anyway_open_ > 0) {
        return;
    }
    save_wait_.start(look_limit_ms_, [this] {
        quit_after_saves_ = false;
        quit_waited_ = true;
        next_quit_question();
    });
}

std::optional<DocumentId> SaveController::next_to_ask() const {
    for (const DocumentRecord& record : list_.records()) {
        const auto looked = quit_looks_.find(record.id);
        const FileLook look = looked != quit_looks_.end() ? looked->second : FileLook::Unknown;
        const bool ask = must_ask(record, look) || pending_.count(record.id) != 0;
        if (ask && !given_up(record.id)) {
            return record.id;
        }
    }
    return std::nullopt;
}

// The quit itself is deferred: it destroys the window, and with it this object.
void SaveController::next_quit_question() {
    // The save of a tab that was closed meanwhile never ends here.
    for (auto it = pending_.begin(); it != pending_.end();) {
        it = list_.find(it->first) == nullptr ? pending_.erase(it) : std::next(it);
    }
    if ((!pending_.empty() && !quit_waited_) || save_anyway_open_ > 0) {
        wait_for_saves();
        return;
    }
    const std::optional<DocumentId> next = next_to_ask();
    if (!next && !quit_looks_fresh_) {
        look_at_every_file(); // while somebody answered a file can have gone
        return;
    }
    if (!next) {
        defer([this] {
            if (next_to_ask()) { // typed in the last moment
                next_quit_question();
                return;
            }
            quitting_ = false;
            quit_looks_.clear();
            const std::function<void()> quit = std::exchange(quit_, nullptr);
            quit();
        });
        return;
    }
    DocumentId id = *next;
    if (wait_for_load(id, true)) {
        return;
    }
    if (pending_.count(id) == 0 &&
        list_.held(id)) { // a close has asked about it, or its new name is asked for
        quitting_ = false;
        return;
    }
    host_.select(id);
    const DocumentRecord* record = list_.find(id);
    auto looked = quit_looks_.find(id);
    const FileLook look = looked != quit_looks_.end() ? looked->second : FileLook::Unknown;
    const bool still_saving = pending_.count(id) != 0;
    OpenQuestion question = close_question_for(
        record->title,
        still_saving ? CloseCase::StillSaving
                     : close_case(record->modified, record->deleted_on_disk, look),
        undecided(id));
    quit_asking_ = true;
    quit_looks_fresh_ = false;
    ask_about(id, question,
              {still_saving ? tr("Wait") : tr("Save"), tr("Close Without Saving"), tr("Cancel")},
              [this, id, still_saving](int button) {
                  quit_asking_ = false;
                  if (button == kFirst && still_saving) {
                      quit_waited_ = false;
                      next_quit_question(); // it may have ended while the question was open
                  } else if (button == kFirst) {
                      quit_saving_ = id;
                      save_decided(id, false, [this, id, round = quit_round_](bool saved) {
                          if (round != quit_round_) {
                              return; // the quit has begun again since
                          }
                          quit_saving_ = 0;
                          if (saved) {
                              const std::optional<SaveHost::Page> page = host_.page(id);
                              quit_saved_[id] = page ? page->edits : 0;
                              quit_looks_[id] = FileLook::Same;
                              next_quit_question();
                          } else {
                              quitting_ = false;
                          }
                      });
                  } else if (button == kCloseWithoutSaving) {
                      const std::optional<SaveHost::Page> page = host_.page(id);
                      quit_skipped_[id] = page ? page->edits : 0;
                      next_quit_question();
                  } else {
                      quitting_ = false;
                  }
              });
}

} // namespace vermilion
