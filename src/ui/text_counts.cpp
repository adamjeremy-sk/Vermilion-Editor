// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Counts a text in slices of a few milliseconds.

#include "ui/text_counts.h"

#include <algorithm>
#include <utility>

#include "ui/gtkx/string.h"

namespace vermilion::ui {

namespace {

constexpr unsigned kTypingMs = 200; // the pause after which typed text is counted
constexpr unsigned kSelectingMs = 50;
constexpr std::int64_t kSliceUs = 6000;
constexpr int kPiece = 20000; // characters taken at a time

} // namespace

TextCounts::TextCounts(std::function<void()> changed) : changed_(std::move(changed)) {}

void TextCounts::follow(GtkTextBuffer* buffer) {
    if (buffer == buffer_.get()) {
        return;
    }
    signals_.clear();
    document_soon_.stop();
    selection_soon_.stop();
    next_.stop();
    counting_document_.reset();
    counting_selection_.reset();
    document_.reset();
    selection_.reset();
    buffer_ = buffer != nullptr ? gtkx::ObjectPtr<GtkTextBuffer>::ref(buffer)
                                : gtkx::ObjectPtr<GtkTextBuffer>();
    if (buffer != nullptr) {
        signals_.push_back(
            gtkx::connect_after<void(GtkTextBuffer*)>(buffer, "changed", [this](GtkTextBuffer*) {
                counting_document_.reset(); // its places are no longer the text's
                counting_selection_.reset();
                count_document(kTypingMs);
                count_selection(kTypingMs);
            }));
        signals_.push_back(gtkx::connect_after<void(GtkTextBuffer*, GtkTextIter*, GtkTextMark*)>(
            buffer, "mark-set", [this](GtkTextBuffer* text, GtkTextIter*, GtkTextMark* mark) {
                if (mark == gtk_text_buffer_get_insert(text) ||
                    mark == gtk_text_buffer_get_selection_bound(text)) {
                    count_selection(kSelectingMs);
                }
            }));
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
        return;
    }
    counting_document_.reset();
    counting_selection_.reset();
    document_soon_.stop();
    selection_soon_.stop();
    next_.stop();
}

void TextCounts::count_document(unsigned wait_ms) {
    if (!wanted_ || !buffer_) {
        return;
    }
    document_soon_.start(wait_ms, [this] {
        counting_document_ = Part{{}, 0, gtk_text_buffer_get_char_count(buffer_.get())};
        work();
    });
}

void TextCounts::count_selection(unsigned wait_ms) {
    if (!wanted_ || !buffer_) {
        return;
    }
    if (!gtk_text_buffer_get_has_selection(buffer_.get())) {
        selection_soon_.stop();
        counting_selection_.reset();
        if (selection_) {
            selection_.reset();
            changed_();
        }
        return;
    }
    selection_soon_.start(wait_ms, [this] {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_selection_bounds(buffer_.get(), &start, &end);
        counting_selection_ =
            Part{{}, gtk_text_iter_get_offset(&start), gtk_text_iter_get_offset(&end)};
        work();
    });
}

// Counts one more piece: false when none is left.
bool TextCounts::step(Part& part) const {
    if (part.at >= part.end) {
        return false;
    }
    const int behind = std::min(part.at + kPiece, part.end);
    GtkTextIter from;
    GtkTextIter to;
    gtk_text_buffer_get_iter_at_offset(buffer_.get(), &from, part.at);
    gtk_text_buffer_get_iter_at_offset(buffer_.get(), &to, behind);
    part.counter.add(gtkx::take_string(gtk_text_buffer_get_text(buffer_.get(), &from, &to, TRUE)));
    part.at = behind;
    return true;
}

// What is selected first: it is looked at now, and mostly small.
void TextCounts::work() {
    const std::int64_t end = g_get_monotonic_time() + kSliceUs;
    bool counted = false;
    for (auto [part, result] : {std::pair(&counting_selection_, &selection_),
                                std::pair(&counting_document_, &document_)}) {
        while (*part && g_get_monotonic_time() < end) {
            if (!step(**part)) {
                *result = (*part)->counter.count();
                part->reset();
                counted = true;
            }
        }
    }
    if (counting_selection_ || counting_document_) {
        next_.start(1, [this] { work(); });
    }
    if (counted) {
        changed_();
    }
}

} // namespace vermilion::ui
