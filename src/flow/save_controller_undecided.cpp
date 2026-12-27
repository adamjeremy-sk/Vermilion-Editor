// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Saving while places of a merge wait for a choice: the file's version of them would be gone, so
// the user is asked first.

#include <optional>
#include <utility>

#include "core/external_messages.h"
#include "core/translate.h"
#include "flow/save_controller.h"

namespace vermilion {

std::size_t SaveController::undecided(DocumentId id) const {
    const std::optional<SaveHost::Page> page = host_.page(id);
    return page && !page->busy ? host_.undecided(id) : 0;
}

// The save of a question that has told of the undecided places.
void SaveController::save_decided(DocumentId id, bool anywhere, std::function<void(bool)> done) {
    const DocumentRecord* record = list_.find(id);
    if (record == nullptr || record->read_only || record->path.empty()) {
        save(id, std::move(done));
        return;
    }
    start(id, record->path, false, anywhere, std::move(done));
}

void SaveController::ask_undecided(DocumentId id, std::size_t places, bool anywhere,
                                   std::function<void(bool)> done) {
    const OpenQuestion question = undecided_question(list_.find(id)->title, places);
    if (quit_asking_) { // one question at a time
        callbacks_.message(question.message);
        if (done) {
            done(false);
        }
        return;
    }
    host_.ask(question.message, question.detail, {tr("Save Anyway"), tr("Show Diff"), tr("Cancel")},
              [this, id, anywhere, done = std::move(done)](int button) {
                  if (button == 0) {
                      save_decided(id, anywhere, done);
                      return;
                  }
                  if (button == 1 && callbacks_.show_diff) {
                      callbacks_.show_diff(id);
                  }
                  if (done) {
                      done(false);
                  }
              });
}

} // namespace vermilion
