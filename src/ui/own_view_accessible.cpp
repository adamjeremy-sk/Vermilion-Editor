// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Answers GTK's questions about the text, and tells it of each change once it is made.

#include "ui/own_view_accessible.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "text/changed_lines.h"
#include "text/text_state.h"

namespace vermilion::ui {

namespace {

constexpr char kKey[] = "vermilion-own-view-accessible";
// A change of more characters is not told with its text, which would be copied to the bus: a reader
// asks for what it reads.
constexpr int kMostTold = 100000;
// Around a place in an enormous line words are looked for within so many characters.
constexpr int kAround = 2000;
// The most that is given at once: D-Bus throws a program off that sends more than 128 MiB.
constexpr std::size_t kMostGiven = 100000000; // bytes

struct Reader {
    Reader(GtkWidget* widget, OwnText& own) : view(widget), text(own), changes(own) {}

    const TextState& state() const { return before != nullptr ? *before : text.state(); }

    GtkWidget* view;
    OwnText& text;
    ChangedLines changes;
    const TextState* before = nullptr; // while GTK is told what went: it asks for that text then
    std::unique_ptr<EditedText::Listener> edited;
    std::unique_ptr<EditedText::Listener> selected;
};

Reader* reader_of(gpointer view) {
    return static_cast<Reader*>(g_object_get_data(G_OBJECT(view), kKey));
}

// GTK 4.14 reads up to a NUL.
GBytes* bytes_of(const std::string& text) {
    return g_bytes_new(text.c_str(), text.size() + 1);
}

int place_in(const TextState& text, unsigned int place) {
    return static_cast<int>(std::min(place, static_cast<unsigned int>(text.characters())));
}

GBytes* contents(GtkAccessibleText* self, unsigned int start, unsigned int end) {
    const Reader* reader = reader_of(self);
    if (reader == nullptr) {
        return bytes_of({});
    }
    const TextState& text = reader->state();
    std::string piece = text.piece(place_in(text, start), place_in(text, end));
    if (piece.size() > kMostGiven) {
        const char* const cut = g_utf8_find_prev_char(piece.data(), piece.data() + kMostGiven);
        piece.resize(static_cast<std::size_t>(cut - piece.data()));
    }
    return bytes_of(piece);
}

struct Range {
    int from = 0;
    int to = 0;
};

// A word or a sentence with the blanks behind it, within its line.
Range part_around(const TextState& text, int at, bool word) {
    const int line = text.line_of(at);
    const int from = std::max(text.line_start(line), at - kAround);
    const int next = line + 1 < text.lines() ? text.line_start(line + 1) : text.characters();
    const int count = std::min(next, at + kAround) - from;
    const std::string bytes = text.piece(from, from + count);
    std::vector<PangoLogAttr> breaks(static_cast<std::size_t>(count) + 1);
    pango_get_log_attrs(bytes.c_str(), static_cast<int>(bytes.size()), -1,
                        pango_language_get_default(), breaks.data(), count + 1);
    const auto starts = [&](int place) {
        const PangoLogAttr& one = breaks[static_cast<std::size_t>(place)];
        return (word ? one.is_word_start : one.is_sentence_start) != 0;
    };
    int first = std::min(at - from, count);
    int last = std::min(first + 1, count);
    while (first > 0 && !starts(first)) {
        --first;
    }
    while (last < count && !starts(last)) {
        ++last;
    }
    return {from + first, from + last};
}

GBytes* contents_at(GtkAccessibleText* self, unsigned int offset,
                    GtkAccessibleTextGranularity granularity, unsigned int* start,
                    unsigned int* end) {
    const Reader* reader = reader_of(self);
    *start = 0;
    *end = 0;
    if (reader == nullptr) {
        return bytes_of({});
    }
    const TextState& text = reader->state();
    const int at = place_in(text, offset);
    Range range;
    switch (granularity) {
    case GTK_ACCESSIBLE_TEXT_GRANULARITY_WORD:
        range = part_around(text, at, true);
        break;
    case GTK_ACCESSIBLE_TEXT_GRANULARITY_SENTENCE:
        range = part_around(text, at, false);
        break;
    case GTK_ACCESSIBLE_TEXT_GRANULARITY_LINE:
    case GTK_ACCESSIBLE_TEXT_GRANULARITY_PARAGRAPH: {
        const int line = text.line_of(at);
        range = {text.line_start(line),
                 line + 1 < text.lines() ? text.line_start(line + 1) : text.characters()};
        break;
    }
    case GTK_ACCESSIBLE_TEXT_GRANULARITY_CHARACTER:
    default:
        range = {at, std::min(at + 1, text.characters())};
    }
    *start = static_cast<unsigned int>(range.from);
    *end = static_cast<unsigned int>(range.to);
    return bytes_of(text.piece(range.from, range.to));
}

unsigned int caret(GtkAccessibleText* self) {
    const Reader* reader = reader_of(self);
    return reader != nullptr ? static_cast<unsigned int>(reader->text.selection().cursor) : 0;
}

gboolean selection(GtkAccessibleText* self, gsize* count, GtkAccessibleTextRange** ranges) {
    const Reader* reader = reader_of(self);
    *count = 0;
    if (ranges != nullptr) {
        *ranges = nullptr;
    }
    if (reader == nullptr || reader->text.selection().empty()) {
        return FALSE;
    }
    const TextSelection now = reader->text.selection();
    *count = 1;
    if (ranges != nullptr) {
        *ranges = g_new(GtkAccessibleTextRange, 1);
        **ranges = {static_cast<gsize>(now.start()), static_cast<gsize>(now.end() - now.start())};
    }
    return TRUE;
}

// None: colours say nothing to a reader. GTK goes through the lists all the same.
gboolean attributes(GtkAccessibleText*, unsigned int, gsize* count, GtkAccessibleTextRange** ranges,
                    char*** names, char*** values) {
    *count = 0;
    if (ranges != nullptr) {
        *ranges = nullptr;
    }
    for (char*** list : {names, values}) {
        if (list != nullptr) {
            *list = g_new0(char*, 1);
        }
    }
    return FALSE;
}

void default_attributes(GtkAccessibleText*, char*** names, char*** values) {
    *names = g_new0(char*, 1);
    *values = g_new0(char*, 1);
}

// However many edits there were in a step, they are told as one.
void tell_edit(Reader& reader) {
    ChangedLines::Change change;
    if (!reader.changes.take(&change)) {
        return;
    }
    auto* text = GTK_ACCESSIBLE_TEXT(reader.view);
    const auto told = [](int from, int to) { return from < to && to - from <= kMostTold; };
    if (told(change.from, change.before_to)) {
        reader.before = &change.before;
        gtk_accessible_text_update_contents(text, GTK_ACCESSIBLE_TEXT_CONTENT_CHANGE_REMOVE,
                                            static_cast<unsigned int>(change.from),
                                            static_cast<unsigned int>(change.before_to));
        reader.before = nullptr;
    }
    if (told(change.from, change.now_to)) {
        gtk_accessible_text_update_contents(text, GTK_ACCESSIBLE_TEXT_CONTENT_CHANGE_INSERT,
                                            static_cast<unsigned int>(change.from),
                                            static_cast<unsigned int>(change.now_to));
    }
}

} // namespace

void own_view_accessible_text(GtkAccessibleTextInterface* functions) {
    functions->get_contents = contents;
    functions->get_contents_at = contents_at;
    functions->get_caret_position = caret;
    functions->get_selection = selection;
    functions->get_attributes = attributes;
    functions->get_default_attributes = default_attributes;
}

void add_own_view_accessible(GtkWidget* view, OwnText& text) {
    auto* reader = new Reader(view, text);
    g_object_set_data_full(G_OBJECT(view), kKey, reader,
                           [](gpointer data) { delete static_cast<Reader*>(data); });
    reader->edited = text.listen_after([reader] { tell_edit(*reader); });
    reader->selected = text.listen_selection([view] {
        gtk_accessible_text_update_caret_position(GTK_ACCESSIBLE_TEXT(view));
        gtk_accessible_text_update_selection_bound(GTK_ACCESSIBLE_TEXT(view));
    });
    gtk_accessible_update_property(GTK_ACCESSIBLE(view), GTK_ACCESSIBLE_PROPERTY_MULTI_LINE, TRUE,
                                   GTK_ACCESSIBLE_PROPERTY_READ_ONLY, TRUE, -1);
}

void drop_own_view_accessible(GtkWidget* view) {
    g_object_set_data(G_OBJECT(view), kKey, nullptr);
}

} // namespace vermilion::ui
