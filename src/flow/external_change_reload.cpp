// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// File > Reload from Disk and the banner's Reload: the user's own reload of a document from its
// file, with the size question first for a file over the large-file limit (F12); and the end of
// every reload, once the file is read.

#include <memory>
#include <string>
#include <utility>

#include "core/external_messages.h"
#include "core/file_place.h"
#include "core/open_messages.h"
#include "core/shown_name.h"
#include "flow/external_change_controller.h"

namespace vermilion {

namespace {

// Keeps a guard ticket until the last copy of the holder is gone. The answer of a question may
// never come (Cancel), and a ticket must be given back exactly once.
class TicketHolder {
public:
    explicit TicketHolder(gpointer ticket) : ticket_(ticket) {}
    ~TicketHolder() { gtkx::AsyncGuard<ExternalChangeController>::free_ticket(ticket_); }

    TicketHolder(const TicketHolder&) = delete;
    TicketHolder& operator=(const TicketHolder&) = delete;

    // The controller, or nullptr once it is gone.
    ExternalChangeController* owner() const {
        return gtkx::AsyncGuard<ExternalChangeController>::peek(ticket_);
    }

private:
    gpointer ticket_;
};

} // namespace

void ExternalChangeController::reload_from_disk(DocumentId id) {
    host_.settle_typing(id); // it is text, which is asked about
    const DocumentRecord* record = list_.find(id);
    std::optional<ExternalChangeHost::PageState> state = host_.page_state(id);
    if (record == nullptr || record->path.empty() || !state) {
        return;
    }
    if (!state->quiet || running_.count(id) != 0) {
        host_.message(reload_busy_message(record->title));
        return;
    }
    running_.insert(id);
    std::string path = record->path;
    gpointer ticket = guard_.ticket();
    inspect_file(path, false, [this, id, path, ticket](const FileInspection& seen) {
        if (gtkx::AsyncGuard<ExternalChangeController>::take(ticket) == nullptr) {
            return;
        }
        on_reload_inspected(id, path, seen);
    });
}

void ExternalChangeController::on_reload_inspected(DocumentId id, const std::string& path,
                                                   const FileInspection& seen) {
    const DocumentRecord* record = list_.find(id);
    std::optional<ExternalChangeHost::PageState> state = host_.page_state(id);
    if (record == nullptr || !state) {
        look_ended(id);
        wanted_.erase(id);
        return;
    }
    if (record->path != path) {
        look_ended(id);
        return;
    }
    if (!state->quiet) {
        look_ended(id);
        host_.message(reload_busy_message(record->title));
        return;
    }
    if (!seen.readable) {
        look_ended(id);
        host_.message(reload_failed_message(record->title));
        return;
    }
    if (!seen.disk.exists) {
        look_ended(id);
        host_.message(reload_missing_message(record->title));
        return;
    }
    if (!over_large_file_limit(seen.disk.size, large_file_limit_mb_)) {
        ask_before_reload(id, seen.disk.size, false);
        return;
    }
    const OpenQuestion question = large_file_question(record->title, seen.disk.size);
    look_ended(id);
    auto holder = std::make_shared<TicketHolder>(guard_.ticket());
    const std::uint64_t size = seen.disk.size;
    host_.ask_reload_anyway(question.message, question.detail, [holder, id, size] {
        ExternalChangeController* self = holder->owner();
        if (self != nullptr) {
            self->when_looked(id, [self, id, size] { self->large_reload_confirmed(id, size); });
        }
    });
}

// The rest of the user's reload once the size is settled. When the size question was asked, the
// question about a large file is left out; the one about unsaved changes stays.
void ExternalChangeController::ask_before_reload(DocumentId id, std::uint64_t size,
                                                 bool large_asked) {
    const DocumentRecord* record = list_.find(id);
    if (record == nullptr) {
        look_ended(id);
        return;
    }
    const ReloadAsk ask =
        reload_ask(record->modified, size, host_.confirm_large_reload() && !large_asked);
    if (ask == ReloadAsk::Nothing) {
        by_hand_.insert(id);
        agree(id);
        start_scan(id, false);
        return;
    }
    const ReloadQuestion question = reload_question(record->title, ask, size);
    look_ended(id);
    auto holder = std::make_shared<TicketHolder>(guard_.ticket());
    host_.ask_reload(question.message, question.detail, question.go, ask == ReloadAsk::LargeFile,
                     [holder, id, ask](bool dont_ask) {
                         ExternalChangeController* self = holder->owner();
                         if (self != nullptr) {
                             const bool stop_asking = ask == ReloadAsk::LargeFile && dont_ask;
                             self->agree(id);
                             self->when_looked(id, [self, id, stop_asking] {
                                 self->reload_confirmed(id, stop_asking);
                             });
                         }
                     });
}

// The answer of the size question may come late: the page must still be there and quiet.
void ExternalChangeController::large_reload_confirmed(DocumentId id, std::uint64_t size) {
    const DocumentRecord* record = list_.find(id);
    std::optional<ExternalChangeHost::PageState> state = host_.page_state(id);
    if (record == nullptr || !state) {
        return;
    }
    if (!state->quiet) {
        host_.message(reload_busy_message(record->title));
        return;
    }
    running_.insert(id);
    ask_before_reload(id, size, true);
}

void ExternalChangeController::reload_confirmed(DocumentId id, bool stop_asking) {
    if (stop_asking) {
        host_.set_confirm_large_reload(false);
    }
    const DocumentRecord* record = list_.find(id);
    std::optional<ExternalChangeHost::PageState> state = host_.page_state(id);
    if (record == nullptr || !state) {
        return;
    }
    if (!state->quiet) {
        host_.message(reload_busy_message(record->title));
        return;
    }
    running_.insert(id);
    by_hand_.insert(id);
    start_scan(id, false);
}

void ExternalChangeController::on_scanned(DocumentId id, bool silent,
                                          const FileProbe::Result& result) {
    FileProbe::Result scanned = result;
    probes_.erase(id);
    const bool by_hand = by_hand_.erase(id) != 0;
    const DocumentRecord* record = list_.find(id);
    std::optional<ExternalChangeHost::PageState> state = host_.page_state(id);
    if (record == nullptr || !state) {
        look_ended(id);
        wanted_.erase(id);
        return;
    }
    if (!scanned.ok) {
        look_ended(id);
        host_.message(reload_failed_message(record->title));
        return;
    }
    const OpenWarning warning =
        reload_warning(scanned.scan, long_line_limit_, record->encoding_chosen, state->wrapped);
    if (silent) {
        if (!state->quiet) {
            look_ended(id);
            wanted_.insert(id);
            return;
        }
        if (record->modified) {
            look_ended(id);
            check(id);
            return;
        }
        // The text would go for good, and all that an Undo leads back to. A document that shows no
        // text already has neither.
        const bool for_good = !record->read_only && scanned.scan.not_all_text;
        if (warning != OpenWarning::None || for_good) {
            show_banner(id, record->deleted_on_disk ? BannerKind::Returned : BannerKind::Changed,
                        file_stamp(scanned.scan));
            look_ended(id);
            return;
        }
        do_reload(id, scanned.scan, by_hand);
        return;
    }
    if (!agreed(id)) { // typed since, while the file was read
        look_ended(id);
        reload_from_disk(id);
        return;
    }
    // An Undo returns the text, unless the history begins anew. File > Reload from Disk has asked.
    const bool for_good = record->needs_save() && scanned.scan.not_all_text && !by_hand;
    if (warning == OpenWarning::None && !for_good) {
        do_reload(id, scanned.scan, by_hand);
        return;
    }
    const std::string title = record->title;
    look_ended(id);
    // The answer is about the text that the question came for: agree() was for that one.
    const auto go = [this, id, by_hand, scan = scanned.scan] {
        when_looked(id, [this, id, by_hand, scan] {
            if (!agreed(id)) {
                reload_from_disk(id);
                return;
            }
            running_.insert(id);
            do_reload(id, scan, by_hand);
        });
    };
    if (warning == OpenWarning::None) {
        const ReloadQuestion question = not_text_question(title);
        host_.ask_reload(question.message, question.detail, question.go, false,
                         [go](bool /*dont_ask*/) { go(); });
        return;
    }
    OpenQuestion question = open_question(title, warning, scanned.scan.longest_line);
    if (for_good) {
        question.detail += "\n" + changes_lost_for_good(title);
    }
    host_.ask_reload_anyway(question.message, question.detail, go);
}

void ExternalChangeController::do_reload(DocumentId id, const ScanResult& scan, bool by_hand) {
    const DocumentRecord* record = list_.find(id);
    if (record == nullptr) {
        look_ended(id);
        return;
    }
    std::string message =
        by_hand ? reloaded_by_hand_message(record->title) : reloaded_message(record->title);
    if (!record->encoding_chosen && encoding_label(scan.format) != encoding_label(record->format)) {
        const std::string label = encoding_label(scan.format);
        message = by_hand ? reloaded_by_hand_encoding_message(record->title, label)
                          : reloaded_encoding_message(record->title, label);
    }
    const std::optional<ExternalChangeHost::PageState> state = host_.page_state(id);
    if (state && leads_elsewhere(FilePlace{state->target, std::nullopt}, scan.target)) {
        message = reloaded_elsewhere_message(record->title, shown_path(scan.target));
    }
    const bool reloaded = host_.reload(id, scan, message);
    if (reloaded) {
        shown_.erase(id);
        host_.hide_banner(id);
    } else {
        wanted_.insert(id);
    }
    look_ended(id);
    if (reloaded) {
        settled(id); // the load has ended already, and could not look while this ran
    }
}

// The banner's Reload: a file over the large-file limit asks the size question first; any other
// file, also one that could not be looked at, goes to the scan, which says what it finds.
void ExternalChangeController::on_banner_inspected(DocumentId id, const std::string& path,
                                                   const FileInspection& seen) {
    const DocumentRecord* record = list_.find(id);
    if (record == nullptr || record->path != path) {
        look_ended(id);
        return;
    }
    if (!seen.readable || !seen.disk.exists ||
        !over_large_file_limit(seen.disk.size, large_file_limit_mb_)) {
        start_scan(id, false);
        return;
    }
    const OpenQuestion question = large_file_question(record->title, seen.disk.size);
    look_ended(id);
    auto holder = std::make_shared<TicketHolder>(guard_.ticket());
    host_.ask_reload_anyway(question.message, question.detail, [holder, id] {
        ExternalChangeController* self = holder->owner();
        if (self != nullptr) {
            self->agree(id);
            self->when_looked(id, [self, id] { self->banner_large_confirmed(id); });
        }
    });
}

void ExternalChangeController::banner_large_confirmed(DocumentId id) {
    const DocumentRecord* record = list_.find(id);
    if (record == nullptr) {
        return;
    }
    running_.insert(id);
    start_scan(id, false);
}

} // namespace vermilion
