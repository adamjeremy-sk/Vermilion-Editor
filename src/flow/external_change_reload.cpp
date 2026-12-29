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

// The questions hold the text (DocumentList::hold()) until they are answered: `go` runs after that.
// The host drops the function of a question that is dismissed, and the hold with it.
void ExternalChangeController::ask_anyway(DocumentId id, const std::string& message,
                                          const std::string& detail, std::function<void()> go) {
    const auto hold =
        std::make_shared<DocumentList::Hold>(list_.hold(id, DocumentList::HoldFor::Question));
    host_.ask_reload_anyway(message, detail, [hold, go = std::move(go)] {
        hold->reset();
        go();
    });
}

void ExternalChangeController::ask_reload(DocumentId id, const std::string& message,
                                          const std::string& detail, const std::string& go_label,
                                          bool offer_dont_ask, std::function<void(bool)> go) {
    const auto hold =
        std::make_shared<DocumentList::Hold>(list_.hold(id, DocumentList::HoldFor::Question));
    host_.ask_reload(message, detail, go_label, offer_dont_ask,
                     [hold, go = std::move(go)](bool dont_ask) {
                         hold->reset();
                         go(dont_ask);
                     });
}

void ExternalChangeController::reload_from_disk(DocumentId id) {
    host_.settle_typing(id); // it is text, which is asked about
    const DocumentRecord* record = list_.find(id);
    std::optional<ExternalChangeHost::PageState> state = host_.page_state(id);
    if (record == nullptr || record->path.empty() || !state) {
        return;
    }
    if (must_wait(id) || running_.count(id) != 0) {
        host_.message(reload_busy_message(record->title));
        return;
    }
    postponed_.erase(id);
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
    if (must_wait(id)) {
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
    ask_anyway(id, question.message, question.detail, [holder, id, size] {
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
        reload_ask(record->needs_save(), size, host_.confirm_large_reload() && !large_asked);
    if (ask == ReloadAsk::Nothing) {
        by_hand_.insert(id);
        agree(id, false);
        start_scan(id, false);
        return;
    }
    const ReloadQuestion question = reload_question(record->title, ask, size);
    look_ended(id);
    auto holder = std::make_shared<TicketHolder>(guard_.ticket());
    ask_reload(id, question.message, question.detail, question.go, ask == ReloadAsk::LargeFile,
               [holder, id, ask](bool dont_ask) {
                   ExternalChangeController* self = holder->owner();
                   if (self != nullptr) {
                       const bool stop_asking = ask == ReloadAsk::LargeFile && dont_ask;
                       self->agree(id, ask == ReloadAsk::DiscardChanges);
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
    if (must_wait(id)) {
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
    if (must_wait(id)) {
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
        if (must_wait(id)) {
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
    if (must_wait(id)) { // a question about the text is open, or a save of it under way
        postpone_reload(id, by_hand);
        return;
    }
    if (saved_since(id)) { // the last word counts: the bar comes when there still is one to say
        look_ended(id);
        check(id);
        return;
    }
    if (!agreed(id)) { // typed since, while the file was read
        look_ended(id);
        reload_from_disk(id);
        return;
    }
    // An Undo returns the text, unless the history begins anew.
    const Agreed& so_far = agreed_.at(id);
    const bool for_good = record->needs_save() && scanned.scan.not_all_text && !so_far.changes_lost;
    const bool answered = so_far.version == file_stamp(scanned.scan).hash; // this very version
    if (answered || (warning == OpenWarning::None && !for_good)) {
        do_reload(id, scanned.scan, by_hand);
        return;
    }
    const std::string title = record->title;
    look_ended(id);
    // The answer is about the text that the question came for, and about this version of the file:
    // it is read again, since it may have changed while the question was open.
    const auto go = [this, id, by_hand, for_good, version = file_stamp(scanned.scan).hash] {
        when_looked(id, [this, id, by_hand, for_good, version] {
            if (!agreed(id)) {
                reload_from_disk(id);
                return;
            }
            agreed_[id].changes_lost = agreed_[id].changes_lost || for_good;
            agreed_[id].version = version;
            scan_again(id, by_hand);
        });
    };
    if (warning == OpenWarning::None) {
        const ReloadQuestion question = not_text_question(title);
        ask_reload(id, question.message, question.detail, question.go, false,
                   [go](bool /*dont_ask*/) { go(); });
        return;
    }
    OpenQuestion question = open_question(title, warning, scanned.scan.longest_line);
    if (for_good) {
        question.detail += "\n" + changes_lost_for_good(title);
    }
    ask_anyway(id, question.message, question.detail, go);
}

void ExternalChangeController::scan_again(DocumentId id, bool by_hand) {
    running_.insert(id);
    if (by_hand) {
        by_hand_.insert(id);
    }
    start_scan(id, false);
}

// Read again then, for the version that the file has by that time.
void ExternalChangeController::postpone_reload(DocumentId id, bool by_hand) {
    postpone(id, [this, id, by_hand] {
        if (agreed(id)) {
            scan_again(id, by_hand);
        } else {
            reload_from_disk(id);
        }
    });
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
    if (must_wait(id)) { // no question over another
        postpone(id, [this, id] {
            if (agreed(id)) {
                on_banner_reload(id);
            } else {
                reload_from_disk(id);
            }
        });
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
    ask_anyway(id, question.message, question.detail, [holder, id] {
        ExternalChangeController* self = holder->owner();
        if (self != nullptr) {
            self->agree(id, false);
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
