// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Translates between places counted in characters and GTK's iterators.

#include "ui/text_of_buffer.h"

#include <algorithm>
#include <utility>

#include "gtkx/signal.h"
#include "gtkx/string.h"
#include "ui/hidden_text.h"
#include "ui/kept_by_gtk.h"
#include "ui/search_marks.h"

namespace vermilion::ui {

namespace {

GtkTextIter iter_at(GtkTextBuffer* buffer, int offset) {
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_offset(buffer, &at, offset);
    return at;
}

int offset_of(GtkTextBuffer* buffer, GtkTextMark* mark) {
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(buffer, &at, mark);
    return gtk_text_iter_get_offset(&at);
}

class QuietHush : public EditedText::Hush {
public:
    explicit QuietHush(GtkTextBuffer* buffer) : quiet_(buffer) {}

private:
    QuietSelection quiet_;
};

class BufferListener : public EditedText::Listener {
public:
    BufferListener(GtkTextBuffer* buffer, EditedText::Changing changing)
        : changing_(std::move(changing)),
          inserting_(gtkx::connect<void(GtkTextBuffer*, GtkTextIter*, const char*, int)>(
              buffer, "insert-text",
              [this](GtkTextBuffer*, GtkTextIter* at, const char* text, int bytes) {
                  changing_(gtk_text_iter_get_offset(at), 0,
                            static_cast<int>(g_utf8_strlen(text, bytes)));
              })),
          deleting_(gtkx::connect<void(GtkTextBuffer*, GtkTextIter*, GtkTextIter*)>(
              buffer, "delete-range", [this](GtkTextBuffer*, GtkTextIter* start, GtkTextIter* end) {
                  const int from = gtk_text_iter_get_offset(start);
                  const int to = gtk_text_iter_get_offset(end);
                  changing_(std::min(from, to), std::abs(to - from), 0);
              })) {}

private:
    EditedText::Changing changing_;
    gtkx::SignalConnection inserting_;
    gtkx::SignalConnection deleting_;
};

} // namespace

TextOfBuffer::TextOfBuffer(GtkTextBuffer* buffer)
    : buffer_(gtkx::ObjectPtr<GtkTextBuffer>::ref(buffer)) {}

int TextOfBuffer::characters() const {
    return gtk_text_buffer_get_char_count(buffer());
}

std::string TextOfBuffer::all() const {
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_bounds(buffer(), &start, &end);
    return gtkx::take_string(gtk_text_buffer_get_text(buffer(), &start, &end, TRUE));
}

std::string TextOfBuffer::piece(int from, int to) const {
    const GtkTextIter start = iter_at(buffer(), from);
    GtkTextIter end = start;
    gtk_text_iter_forward_chars(&end, to - from);
    return gtkx::take_string(gtk_text_iter_get_slice(&start, &end));
}

bool TextOfBuffer::starts_line(int at) const {
    const GtkTextIter place = iter_at(buffer(), at);
    return gtk_text_iter_starts_line(&place) != FALSE;
}

int TextOfBuffer::line_of(int at) const {
    const GtkTextIter place = iter_at(buffer(), at);
    return gtk_text_iter_get_line(&place);
}

int TextOfBuffer::line_start(int line) const {
    if (line >= gtk_text_buffer_get_line_count(buffer())) {
        return characters();
    }
    GtkTextIter start;
    gtk_text_buffer_get_iter_at_line(buffer(), &start, line);
    return gtk_text_iter_get_offset(&start);
}

TextSelection TextOfBuffer::selection() const {
    return {offset_of(buffer(), gtk_text_buffer_get_selection_bound(buffer())),
            offset_of(buffer(), gtk_text_buffer_get_insert(buffer()))};
}

void TextOfBuffer::select(TextSelection selection) {
    const GtkTextIter cursor = iter_at(buffer(), selection.cursor);
    const GtkTextIter anchor = iter_at(buffer(), selection.anchor);
    gtk_text_buffer_select_range(buffer(), &cursor, &anchor);
}

void TextOfBuffer::replace(int from, int to, std::string_view with) {
    GtkTextIter start = iter_at(buffer(), from);
    if (to > from) {
        GtkTextIter end = start;
        gtk_text_iter_forward_chars(&end, to - from);
        gtk_text_buffer_delete(buffer(), &start, &end);
    }
    if (!with.empty()) {
        gtk_text_buffer_insert(buffer(), &start, with.data(), static_cast<int>(with.size()));
    }
}

void TextOfBuffer::begin_step() {
    gtk_text_buffer_begin_user_action(buffer());
}

void TextOfBuffer::end_step() {
    gtk_text_buffer_end_user_action(buffer());
}

std::unique_ptr<EditedText::Hush> TextOfBuffer::hush() {
    return std::make_unique<QuietHush>(buffer());
}

std::unique_ptr<EditedText::Listener> TextOfBuffer::listen(Changing changing) {
    return std::make_unique<BufferListener>(buffer(), std::move(changing));
}

void SearchedBuffer::show_matches(const std::vector<TextMatch>* matches) {
    show_search_marks(buffer(), matches);
}

std::vector<TextMatch> SearchedBuffer::hidden() const {
    return hidden_ranges(buffer());
}

SearchedText searched_text(GtkTextBuffer* buffer) {
    constexpr char kKey[] = "vermilion-searched-text";
    if (buffer == nullptr) {
        return {};
    }
    using Kept = std::weak_ptr<SearchedBuffer>; // the text keeps the buffer, not the other way
    auto* kept = static_cast<Kept*>(g_object_get_data(G_OBJECT(buffer), kKey));
    if (kept == nullptr) {
        kept = new Kept();
        g_object_set_data_full(G_OBJECT(buffer), kKey, kept,
                               [](gpointer data) { delete static_cast<Kept*>(data); });
    }
    std::shared_ptr<SearchedBuffer> text = kept->lock();
    if (text == nullptr) {
        text = std::make_shared<SearchedBuffer>(buffer);
        *kept = text;
    }
    return {text, text};
}

} // namespace vermilion::ui
