// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Inserts the text of a file in slices, and what is no text in it as escapes.

#include "ui/document_loader.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "core/invalid_text.h"
#include "ui/text_colours.h"

namespace vermilion::ui {

namespace {

constexpr std::size_t kSlice = 64 * 1024; // in one insert
// The same for bytes that are shown as escapes, three characters each: whole lines of them.
constexpr std::size_t kInvalidSlice = 200 * kEscapesInLine;
constexpr std::int64_t kTurnUs = 8000; // in one turn of the main loop

} // namespace

DocumentLoader::DocumentLoader(GtkTextBuffer* buffer, std::shared_ptr<const std::string> bytes,
                               TextEncoding encoding, Callbacks callbacks, unsigned progress_ms)
    : buffer_(buffer), callbacks_(std::move(callbacks)),
      read_(text_for_editor(std::move(bytes), encoding)),
      progress_us_(static_cast<std::int64_t>(progress_ms) * 1000),
      told_us_(g_get_monotonic_time()) {
    // At the priority of what a person does: a large file is not to wait for a busy window, nor the
    // window for it.
    source_ = g_idle_add_full(G_PRIORITY_DEFAULT, &DocumentLoader::on_turn, this, nullptr);
}

DocumentLoader::~DocumentLoader() {
    if (source_ != 0) {
        g_source_remove(source_);
    }
}

gboolean DocumentLoader::on_turn(gpointer data) {
    auto* self = static_cast<DocumentLoader*>(data);
    const std::int64_t end = g_get_monotonic_time() + kTurnUs;
    const std::size_t size = self->read_.text->size();
    while (self->done_ < size && g_get_monotonic_time() < end) {
        self->insert_slice();
    }
    if (self->done_ < size) {
        self->report();
        return G_SOURCE_CONTINUE;
    }
    self->source_ = 0;
    // The callback may destroy this object, so it runs last, from a local copy.
    const std::function<void(Outcome)> finished = std::move(self->callbacks_.finished);
    finished(self->invalid_ ? Outcome::LoadedWithInvalidBytes : Outcome::Loaded);
    return G_SOURCE_REMOVE;
}

void DocumentLoader::insert_slice() {
    const std::string_view text = *read_.text;
    GtkTextIter at;
    gtk_text_buffer_get_end_iter(buffer_, &at);
    if (done_ == part_end_) {
        const TextPart part = text_part_at(text, done_);
        part_end_ = part.end;
        part_valid_ = part.valid;
    }
    if (!part_valid_) {
        insert_escapes(text, &at);
        return;
    }
    std::size_t end = std::min(done_ + kSlice, part_end_);
    while (end < part_end_ && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
        --end; // not in the middle of a character
    }
    gtk_text_buffer_insert(buffer_, &at, text.data() + done_, static_cast<int>(end - done_));
    done_ = end;
}

// As many whole lines of escapes as go into one insert.
void DocumentLoader::insert_escapes(std::string_view text, GtkTextIter* at) {
    const std::size_t end = std::min(done_ + kInvalidSlice, part_end_);
    const std::string shown = escapes_of(text.substr(done_, end - done_));
    const int start_offset = gtk_text_iter_get_offset(at);
    gtk_text_buffer_insert(buffer_, at, shown.data(), static_cast<int>(shown.size()));
    GtkTextIter start;
    gtk_text_buffer_get_iter_at_offset(buffer_, &start, start_offset);
    TextColours::of(buffer_).mark_wrong(start, *at);
    invalid_ = true;
    done_ = end;
}

void DocumentLoader::report() {
    const std::int64_t now = g_get_monotonic_time();
    const auto percent = static_cast<int>(done_ * 100 / read_.text->size());
    if (percent != percent_ && now - told_us_ >= progress_us_) {
        percent_ = percent;
        told_us_ = now;
        callbacks_.progress(percent);
    }
}

} // namespace vermilion::ui
