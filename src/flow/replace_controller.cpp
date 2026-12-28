// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The Replace window's logic: the replacement text, the scope, Replace and Replace All.

#include "flow/replace_controller.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "core/search_messages.h"
#include "core/search_replacement.h"

namespace vermilion {

ReplaceController::ReplaceController(SearchController& search,
                                     std::unique_ptr<DebounceTimer> job_timer)
    : search_(search), timer_(std::move(job_timer)) {
    // A tab change ends a running job while its session still exists.
    search_.set_on_text_changing([this]() {
        if (job_.has_value()) {
            finish_job(ReplaceJobEnd::TextChanged, true);
        }
        range_.reset();
    });
}

ReplaceController::~ReplaceController() {
    search_.set_on_text_changing(nullptr);
    if (job_.has_value()) {
        finish_job(ReplaceJobEnd::Cancelled, false);
    }
}

void ReplaceController::set_replacement(const std::string& text) {
    replacement_ = text;
}

std::optional<std::string> ReplaceController::replacement_problem() const {
    if (search_.searched() == nullptr || search_.status_is_problem()) {
        return std::nullopt;
    }
    std::optional<std::string> error = replacement_error(search_.options(), replacement_);
    if (!error.has_value()) {
        return std::nullopt;
    }
    return replacement_problem_message(*error);
}

void ReplaceController::remember_range(const TextSelection& selected) {
    range_ = std::make_unique<FollowedRange>(*search_.searched(), selected.start(), selected.end());
}

bool ReplaceController::has_range() const {
    return range_ != nullptr && !range_->gone() && range_->from() < range_->to();
}

void ReplaceController::capture_selection() {
    range_.reset();
    scope_ = ReplaceScope::WholeDocument;
    const EditedText* text = search_.searched();
    if (text == nullptr || text->selection().empty()) {
        return;
    }
    const TextSelection selected = text->selection();
    remember_range(selected);
    if (text->line_of(selected.start()) != text->line_of(selected.end())) {
        scope_ = ReplaceScope::SelectionOnly;
    }
}

bool ReplaceController::selection_available() const {
    const EditedText* text = search_.searched();
    return has_range() || (text != nullptr && !text->selection().empty());
}

bool ReplaceController::choose_scope(ReplaceScope scope) {
    if (scope == ReplaceScope::WholeDocument) {
        scope_ = ReplaceScope::WholeDocument;
        return true;
    }
    const EditedText* text = search_.searched();
    if (text != nullptr && !text->selection().empty()) {
        remember_range(text->selection());
    } else if (!has_range()) {
        return false;
    }
    scope_ = ReplaceScope::SelectionOnly;
    return true;
}

ReplaceScope ReplaceController::scope() const {
    return scope_;
}

bool ReplaceController::refuse_read_only() {
    if (search_.searched() == nullptr || !read_only()) {
        return false;
    }
    search_.show_message(replace_read_only_message());
    return true;
}

ReplaceResult ReplaceController::replace() {
    if (job_.has_value()) {
        return ReplaceResult();
    }
    search_.apply();
    if (refuse_read_only()) {
        ReplaceResult refused;
        refused.refused = true;
        return refused;
    }
    SearchSession* session = search_.session();
    if (session == nullptr) {
        return ReplaceResult();
    }
    if (range_ != nullptr) {
        range_->set_kept(true);
    }
    ReplaceResult result = session->replace(replacement_);
    if (range_ != nullptr) {
        range_->set_kept(false);
    }
    if (result.refused) {
        return result;
    }
    if (result.replaced && !result.next.found) {
        search_.show_message(replaced_message(1));
    } else if (result.next.found && result.next.wrapped) {
        search_.show_message(wrapped_message(true));
    } else {
        search_.show_message("");
    }
    return result;
}

std::string ReplaceController::status() const {
    if (job_.has_value()) {
        return replacing_message(job_->replaced, job_->total);
    }
    std::optional<std::string> problem = replacement_problem();
    if (problem.has_value()) {
        return *problem;
    }
    return search_.status();
}

bool ReplaceController::status_is_problem() const {
    return !job_.has_value() && (search_.status_is_problem() || replacement_problem().has_value());
}

} // namespace vermilion
