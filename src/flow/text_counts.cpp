// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Counts a state of the text, which stays as it is while somebody goes on typing.

#include "flow/text_counts.h"

#include <utility>

namespace vermilion {

namespace {

constexpr unsigned kTypingMs = 200; // the pause after which typed text is counted
constexpr unsigned kSelectingMs = 50;

} // namespace

TextCounts::TextCounts(std::function<void()> changed) : changed_(std::move(changed)) {}

void TextCounts::follow(std::shared_ptr<OwnText> text) {
    if (text == text_) {
        return;
    }
    edited_.reset();
    selected_.reset();
    counting_document_.stop();
    counting_selection_.stop();
    document_.reset();
    selection_.reset();
    text_ = std::move(text);
    if (text_ != nullptr) {
        edited_ = text_->listen_after([this] {
            count_document(kTypingMs);
            count_selection(kTypingMs);
        });
        selected_ = text_->listen_selection([this] { count_selection(kSelectingMs); });
        count_document(0);
        count_selection(0);
    }
    changed_();
}

void TextCounts::set_wanted(bool wanted) {
    if (wanted == wanted_) {
        return;
    }
    wanted_ = wanted;
    if (wanted) {
        count_document(0);
        count_selection(0);
    } else {
        counting_document_.stop();
        counting_selection_.stop();
    }
}

void TextCounts::count_document(unsigned wait_ms) {
    if (wanted_ && text_ != nullptr) {
        count(counting_document_, wait_ms, false, document_);
    }
}

void TextCounts::count_selection(unsigned wait_ms) {
    if (!wanted_ || text_ == nullptr) {
        return;
    }
    if (!text_->selection().empty()) {
        count(counting_selection_, wait_ms, true, selection_);
        return;
    }
    counting_selection_.stop();
    if (selection_) {
        selection_.reset();
        changed_();
    }
}

void TextCounts::count(Count& count, unsigned wait_ms, bool selected,
                       std::optional<TextCount>& result) {
    count.scope.reset(); // what it counts is old
    count.soon.start(wait_ms, [this, &count, selected, &result] {
        const TextState state = text_->state();
        const TextSelection range =
            selected ? text_->selection() : TextSelection{0, state.characters()};
        count.scope = std::make_unique<BackgroundScope>();
        count.scope->run<TextCount>(
            [state, range](const CancelCheck& cancelled) {
                WordCounter counter;
                state.read(range.start(), range.end(), [&](std::string_view part) {
                    counter.add(part);
                    return !cancelled();
                });
                return counter.count();
            },
            [this, &result](TextCount counted) {
                result = counted;
                changed_();
            },
            BackgroundPriority::Normal);
    });
}

} // namespace vermilion
