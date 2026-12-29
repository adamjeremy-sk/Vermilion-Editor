// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The answers of questions about a reload that come while the document's file is being looked at:
// they wait for the end of the look.

#include <utility>
#include <vector>

#include "core/external_messages.h"
#include "flow/external_change_controller.h"
#include "gtkx/soon.h"

namespace vermilion {

namespace {

bool same_bytes(const FileStamp& a, const FileStamp& b) {
    return a.hash == b.hash && a.size == b.size && (a.hash || a.mtime_us == b.mtime_us);
}

} // namespace

// What waits is done from the main loop: whoever calls this still has work to do.
void ExternalChangeController::look_ended(DocumentId id) {
    running_.erase(id);
    if (answers_.count(id) != 0) {
        gtkx::run_soon(&ExternalChangeController::run_answers, guard_.ticket());
    }
}

void ExternalChangeController::when_looked(DocumentId id, std::function<void()> work) {
    if (running_.count(id) != 0) {
        answers_[id] = Answer{std::move(work), g_get_monotonic_time()};
    } else {
        work();
    }
}

void ExternalChangeController::agree(DocumentId id, bool changes_lost) {
    const std::optional<ExternalChangeHost::PageState> state = host_.page_state(id);
    agreed_[id] =
        Agreed{state ? state->edits : 0, list_.save_wishes(id), changes_lost, std::nullopt};
}

bool ExternalChangeController::agreed(DocumentId id) const {
    const std::optional<ExternalChangeHost::PageState> state = host_.page_state(id);
    const auto at = agreed_.find(id);
    return state && at != agreed_.end() && at->second.edits == state->edits;
}

bool ExternalChangeController::saved_since(DocumentId id) const {
    const auto at = agreed_.find(id);
    return at != agreed_.end() && at->second.saves != list_.save_wishes(id);
}

// What the person has asked for is judged anew then. A save (also one that they gave up at its
// question) or Keep mine in between has settled the matter: the file is looked at instead, and the
// bar comes when there still is something to tell.
void ExternalChangeController::postpone(DocumentId id, std::function<void()> work) {
    const std::optional<ExternalChangeHost::PageState> state = host_.page_state(id);
    postponed_[id] = [this, id, known = state ? state->baseline : std::nullopt,
                      saves = list_.save_wishes(id), work = std::move(work)] {
        const std::optional<ExternalChangeHost::PageState> now = host_.page_state(id);
        const bool settled = !now || list_.save_wishes(id) != saves || !now->baseline || !known ||
                             now->baseline->path != known->path ||
                             !same_bytes(now->baseline->stamp, known->stamp);
        if (settled) {
            check(id);
        } else {
            work();
        }
    };
    look_ended(id);
    settled(id); // the hold may have ended by now
}

void ExternalChangeController::run_answers(gpointer ticket) {
    ExternalChangeController* self = gtkx::AsyncGuard<ExternalChangeController>::take(ticket);
    if (self == nullptr) {
        return;
    }
    std::vector<DocumentId> ready;
    for (const auto& [id, answer] : self->answers_) {
        if (self->running_.count(id) == 0) {
            ready.push_back(id);
        }
    }
    for (const DocumentId id : ready) {
        const Answer answer = std::move(self->answers_.at(id));
        self->answers_.erase(id);
        const std::int64_t waited_ms = (g_get_monotonic_time() - answer.since_us) / 1000;
        const DocumentRecord* record = self->list_.find(id);
        if (waited_ms < static_cast<std::int64_t>(self->answer_limit_ms_)) {
            answer.work();
        } else if (record != nullptr) {
            self->host_.message(reload_busy_message(record->title));
        }
        self->settled(id); // a check that stood back; it waits again when the reload has begun
    }
}

} // namespace vermilion
