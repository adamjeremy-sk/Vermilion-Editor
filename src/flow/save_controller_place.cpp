// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Save As once a name is chosen: the look at the name off the main loop, the refusal of a name
// inside an encrypted project or shown by another tab, then the save.

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/encrypted_messages.h"
#include "core/save_messages.h"
#include "core/shown_name.h"
#include "flow/save_controller.h"

namespace vermilion {

void SaveController::save_to(DocumentId id, const std::string& path,
                             std::function<void(bool)> done) {
    struct Place {
        PathLook look;
        std::optional<std::string> open_as; // another tab's file, which this name leads to
    };
    std::vector<std::string> others;
    for (const DocumentRecord& record : list_.records()) {
        if (record.id != id && !record.path.empty()) {
            others.push_back(record.path);
        }
    }
    want_save(id);
    const unsigned number = ++name_number_;
    const std::optional<SaveHost::Page> page = host_.page(id);
    NameLook& waiting = name_looks_[number]; // the text that the name is for stays until then
    waiting.hold = list_.hold(id, DocumentList::HoldFor::Work);
    waiting.limit.start(look_limit_ms_, [this, number] { name_looks_.erase(number); });
    looks_.run<Place>(
        [path, others = std::move(others), looker = looker_](const CancelCheck&) {
            Place place;
            place.look = looker(path);
            if (!place.look.place && place.look.kind == PathKind::File) {
                place.open_as = same_file_among(path, others);
            }
            return place;
        },
        [this, id, path, done, number, edits = page ? page->edits : 0](Place place) {
            DocumentList::Hold hold;
            if (const auto look = name_looks_.find(number); look != name_looks_.end()) {
                hold = std::move(look->second.hold);
                name_looks_.erase(look);
            }
            // After its limit nothing held the text, and another one was not meant.
            const std::optional<SaveHost::Page> now = host_.page(id);
            if (!hold && now && now->edits != edits) {
                callbacks_.message(busy_message(list_.find(id)->title));
                if (done) {
                    done(false);
                }
                return;
            }
            save_looked(id, path, place.look, place.open_as.value_or(path), done);
        },
        BackgroundPriority::Normal);
}

// Another tab may have taken the name while the look ran, so it is asked only now; a document
// that closed meanwhile is not saved (start).
void SaveController::save_looked(DocumentId id, const std::string& path, const PathLook& look,
                                 const std::string& open_as, std::function<void(bool)> done) {
    if (look.place) {
        host_.forget_recent(path);
        const OpenQuestion refusal =
            encrypted_save_refusal(shown_basename(path), look.place->digits);
        callbacks_.message(refusal.message + ".");
        callbacks_.error(refusal.message, refusal.detail);
        if (done) {
            done(false);
        }
        return;
    }
    // A name that a save gives another document counts before that save has ended.
    const DocumentRecord* other = list_.find_by_path(path);
    if (other == nullptr || other->id == id) {
        const DocumentRecord* same = list_.find_by_path(open_as);
        other = same != nullptr ? same : other;
    }
    for (const auto& [saving, pending] : pending_) {
        if (saving != id && pending.path == path && list_.find(saving) != nullptr) {
            other = list_.find(saving);
        }
    }
    if (other != nullptr && other->id != id) {
        const OpenQuestion problem = already_open_error(other->title);
        callbacks_.error(problem.message, problem.detail);
        if (done) {
            done(false);
        }
        return;
    }
    const DocumentRecord* record = list_.find(id);
    if (record != nullptr && record->path == path) {
        save_own(id, true, std::move(done)); // its own file: what a save asks is asked
        return;
    }
    start(id, path, false, true, std::move(done));
}

} // namespace vermilion
