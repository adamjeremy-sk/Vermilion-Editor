// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// TextColours: follows the buffer's edits, reads its lines and puts the tags on those in view.

#include "ui/text_colours.h"

#include <algorithm>
#include <limits>
#include <string>
#include <utility>

#include "gtkx/string.h"
#include "ui/code_view.h"
#include "ui/languages.h"
#include "ui/view_rows.h"

namespace vermilion::ui {

namespace {

constexpr char kKey[] = "vermilion-text-colours";
// How long the reading may hold a drawing up, and how long each of its turns is after that.
constexpr std::int64_t kDrawUs = 8000;
constexpr std::int64_t kSoonUs = 10000;
constexpr std::int64_t kIdleUs = 8000;

std::string line_text(GtkTextBuffer* buffer, int line) {
    GtkTextIter start;
    gtk_text_buffer_get_iter_at_line(buffer, &start, line);
    GtkTextIter end = start;
    if (gtk_text_iter_ends_line(&end) == FALSE) {
        gtk_text_iter_forward_to_line_end(&end);
    }
    return gtkx::take_string(gtk_text_iter_get_slice(&start, &end));
}

std::function<bool()> until(std::int64_t limit_us) {
    const std::int64_t end = g_get_monotonic_time() + limit_us;
    return [end] { return g_get_monotonic_time() < end; };
}

} // namespace

void set_tag_style(GtkTextTag* tag, const TextStyle& style) {
    const auto colour = [tag](const char* name, const std::optional<std::string>& value) {
        g_object_set(tag, name, value.has_value() ? value->c_str() : nullptr, nullptr);
    };
    colour("foreground", style.foreground);
    colour("background", style.background);
    colour("paragraph-background", style.line_background);
    g_object_set(tag, "weight",
                 style.bold.value_or(false) ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL, "weight-set",
                 style.bold.has_value() ? TRUE : FALSE, "style",
                 style.italic.value_or(false) ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL,
                 "style-set", style.italic.has_value() ? TRUE : FALSE, "underline",
                 style.underline.value_or(false) ? PANGO_UNDERLINE_SINGLE : PANGO_UNDERLINE_NONE,
                 "underline-set", style.underline.has_value() ? TRUE : FALSE, "strikethrough",
                 style.strikethrough.value_or(false) ? TRUE : FALSE, "strikethrough-set",
                 style.strikethrough.has_value() ? TRUE : FALSE, "scale", style.scale.value_or(1.0),
                 "scale-set", style.scale.has_value() ? TRUE : FALSE, nullptr);
}

TextColours& TextColours::of(GtkTextBuffer* buffer) {
    auto* colours = static_cast<TextColours*>(g_object_get_data(G_OBJECT(buffer), kKey));
    if (colours == nullptr) {
        colours = new TextColours(buffer);
        g_object_set_data_full(G_OBJECT(buffer), kKey, colours,
                               [](gpointer data) { delete static_cast<TextColours*>(data); });
    }
    return *colours;
}

// Both handlers run after GTK's own, which leaves the place behind the inserted text, and at the
// deleted one.
TextColours::TextColours(GtkTextBuffer* buffer)
    : buffer_(buffer), lines_(gtk_text_buffer_get_line_count(buffer)) {
    inserted_ = gtkx::connect_after<void(GtkTextBuffer*, GtkTextIter*, gchar*, gint)>(
        buffer_, "insert-text", [this](GtkTextBuffer*, GtkTextIter* end, gchar*, gint) {
            const int more = gtk_text_buffer_get_line_count(buffer_) - lines_;
            note_edit(gtk_text_iter_get_line(end) - more, 1, 1 + more);
        });
    deleted_ = gtkx::connect_after<void(GtkTextBuffer*, GtkTextIter*, GtkTextIter*)>(
        buffer_, "delete-range", [this](GtkTextBuffer*, GtkTextIter* at, GtkTextIter*) {
            const int fewer = lines_ - gtk_text_buffer_get_line_count(buffer_);
            note_edit(gtk_text_iter_get_line(at), 1 + fewer, 1);
        });
}

TextColours::~TextColours() {
    if (source_ != 0) {
        g_source_remove(source_);
    }
}

void TextColours::listen(std::function<void()> language, std::function<void(int, int)> lines) {
    language_changed_ = std::move(language);
    lines_reread_ = std::move(lines);
}

void TextColours::set_language(const LanguageInfo* language) {
    if (language == language_) {
        return;
    }
    language_ = language;
    restart();
    if (language_changed_) {
        language_changed_();
    }
}

void TextColours::set_scheme(std::shared_ptr<const StyleScheme> scheme) {
    if (scheme == scheme_) {
        return;
    }
    scheme_ = std::move(scheme);
    clear_tags();
    if (text_ != nullptr) {
        text_->nothing_shown();
    }
    if (wrong_ != nullptr) {
        style_wrong();
    }
    show_in_view();
}

void TextColours::style_wrong() {
    const TextStyle* style = scheme_ != nullptr ? scheme_->find("def:error") : nullptr;
    set_tag_style(wrong_, style != nullptr ? *style : TextStyle{});
}

void TextColours::mark_wrong(const GtkTextIter& start, const GtkTextIter& end) {
    if (wrong_ == nullptr) {
        wrong_ = gtk_text_buffer_create_tag(buffer_, nullptr, nullptr);
        style_wrong();
    }
    gtk_text_buffer_apply_tag(buffer_, wrong_, &start, &end);
}

void TextColours::restart() {
    clear_tags();
    text_.reset();
    told_stopped_ = false;
    edit_removed_ = 0;
    edit_added_ = 0;
    wanted_ = -1;
    looks_line_ = -1;
    lines_ = gtk_text_buffer_get_line_count(buffer_);
    if (language_ == nullptr) {
        return;
    }
    if (languages().find(language_->id) == nullptr) {
        return; // it was a personal one, and is gone
    }
    std::shared_ptr<LineHighlighter> highlighter = languages().highlighter(language_->id);
    if (highlighter == nullptr) {
        g_warning("Vermilion: the language %s: %s", language_->id.c_str(),
                  languages().read_error().c_str());
        return;
    }
    text_ = std::make_unique<HighlightText>(std::move(highlighter), lines_,
                                            [this](int line) { return line_text(buffer_, line); });
    schedule(false);
    show_in_view();
}

// The view of the buffer, if it has one, asks for the lines that it shows.
void TextColours::show_in_view() {
    const auto view = view_of(buffer_);
    if (view && VERMILION_IS_CODE_VIEW(view.get())) {
        CodeView::of(GTK_WIDGET(view.get())).show_soon();
    }
}

// Taking a tag out of the table takes it off the text.
void TextColours::clear_tags() {
    GtkTextTagTable* table = gtk_text_buffer_get_tag_table(buffer_); // borrowed
    for (const auto& [look, tag] : tags_) {
        if (tag != nullptr) {
            gtk_text_tag_table_remove(table, tag);
        }
    }
    tags_.clear();
}

// Puts an edit together with those that wait: the lines between them count as changed too. `first`
// and `removed` are lines of the text as it stood before this edit, with the others in it.
void TextColours::note_edit(int first, int removed, int added) {
    lines_ += added - removed;
    looks_line_ = -1;
    if (text_ == nullptr) {
        return;
    }
    if (edit_removed_ == 0 && edit_added_ == 0) {
        edit_first_ = first;
        edit_removed_ = removed;
        edit_added_ = added;
    } else {
        const int from = std::min(edit_first_, first);
        const int to = std::max(edit_first_ + edit_added_, first + removed);
        edit_removed_ += (edit_first_ - from) + (to - (edit_first_ + edit_added_));
        edit_added_ = to - from - removed + added;
        edit_first_ = from;
    }
    schedule(false);
    show_in_view();
}

void TextColours::take_edits() {
    if (edit_removed_ != 0 || edit_added_ != 0) {
        text_->changed(edit_first_, std::exchange(edit_removed_, 0), std::exchange(edit_added_, 0));
    }
}

void TextColours::tell_reread() {
    int first = 0;
    int last = 0;
    if (text_->take_reread(&first, &last)) {
        show_in_view();
        if (lines_reread_) {
            lines_reread_(first, last);
        }
    }
}

bool TextColours::show(int first, int last) {
    if (text_ == nullptr || scheme_ == nullptr) {
        return true;
    }
    const bool all = read_to(last, kDrawUs);
    wanted_ = -1; // of an earlier place in the text
    paint(first, std::min(last, text_->known() - 1));
    if (!all) {
        wanted_ = last;
        schedule(true);
    }
    return all;
}

void TextColours::check(int first, int last) {
    if (text_ == nullptr || scheme_ == nullptr) {
        return;
    }
    bool shown = edit_removed_ == 0 && edit_added_ == 0 && last < text_->known();
    for (int line = first; shown && line <= last; ++line) {
        shown = !text_->stale(line);
    }
    if (!shown) {
        show_in_view();
    }
}

bool TextColours::read_to(int line, std::int64_t limit_us) {
    if (text_ == nullptr) {
        return true;
    }
    take_edits();
    const int last = std::min(line, text_->lines() - 1);
    if (text_->known() <= last) {
        text_->read_past(last, until(limit_us));
        looks_line_ = -1;
        tell_reread();
    }
    return text_->known() > last;
}

int TextColours::finish(int first, int last, std::int64_t limit_us) {
    if (text_ == nullptr) {
        return last - first + 1;
    }
    const bool all = read_to(last, limit_us);
    const int end = std::min({last, text_->lines() - 1, text_->known() - 1});
    if (scheme_ != nullptr && first <= end) {
        paint(first, end);
    }
    return all ? last - first + 1 : std::max(end - first + 1, 0);
}

const std::vector<LineLooks::Classes>& TextColours::classes_of(int line) {
    static const std::vector<LineLooks::Classes> kNone;
    if (text_ == nullptr) {
        return kNone;
    }
    take_edits();
    if (line < 0 || line >= text_->known()) {
        return kNone;
    }
    if (line != looks_line_) {
        text_->looks(line, &looks_);
        looks_line_ = line;
    }
    return looks_.classes;
}

std::uint8_t TextColours::classes_at(const GtkTextIter& at) {
    const int byte = gtk_text_iter_get_line_index(&at);
    const auto& classes = classes_of(gtk_text_iter_get_line(&at));
    const auto part =
        std::upper_bound(classes.begin(), classes.end(), byte,
                         [](int place, const LineLooks::Classes& one) { return place < one.end; });
    return part != classes.end() && part->start <= byte ? part->classes : std::uint8_t{0};
}

// The rest of a view that waits takes turns with what GTK has to measure, after every drawing: the
// place may be far down in the text, and until it is reached the window has to go on. Anything
// else comes after both.
void TextColours::schedule(bool soon) {
    if (source_ != 0) {
        if (source_soon_ || !soon) {
            return;
        }
        g_source_remove(source_);
    }
    source_soon_ = soon;
    source_ = g_idle_add_full(
        soon ? GTK_TEXT_VIEW_PRIORITY_VALIDATE : GTK_TEXT_VIEW_PRIORITY_VALIDATE + 5,
        [](gpointer data) -> gboolean {
            auto* colours = static_cast<TextColours*>(data);
            colours->source_ = 0;
            colours->work();
            return G_SOURCE_REMOVE;
        },
        this, nullptr); // the destructor removes it
}

void TextColours::work() {
    if (text_ == nullptr) {
        return;
    }
    if (wanted_ >= 0) {
        if (read_to(wanted_, kSoonUs)) {
            wanted_ = -1;
            show_in_view();
        } else {
            schedule(true);
            return;
        }
    } else {
        read_to(text_->lines() - 1, kIdleUs);
    }
    if (!text_->complete()) {
        schedule(false);
    } else if (text_->highlighter().stopped() && !std::exchange(told_stopped_, true)) {
        tell_stopped_language(language_->name);
    }
}

void TextColours::paint(int first, int last) {
    for (int line = first; line <= last; ++line) {
        if (!text_->stale(line)) {
            continue;
        }
        int end = line;
        bool bare = true;
        while (end <= last && text_->stale(end)) {
            bare = bare && text_->bare(end);
            ++end;
        }
        if (!bare) {
            GtkTextIter from;
            gtk_text_buffer_get_iter_at_line(buffer_, &from, line);
            GtkTextIter to;
            gtk_text_buffer_get_iter_at_line(buffer_, &to, end - 1);
            gtk_text_iter_forward_line(&to); // the end of the text behind the last line
            for (const auto& [look, tag] : tags_) {
                if (tag != nullptr) {
                    gtk_text_buffer_remove_tag(buffer_, tag, &from, &to);
                }
            }
        }
        for (; line < end; ++line) {
            paint_line(line);
        }
    }
}

// The tags end where the text of the line does, before its line break: while GTK 4.14 builds the
// lines of a drawing it keeps the style that the last one ended with, also past a line that it has
// from before, and a comment of many lines lost its colour that way. From the end of the line to
// its start, with one iterator: GTK finds a place from the start of the line on, past every tag on
// the way, and asked for a place by its byte it goes through the whole line.
void TextColours::paint_line(int line) {
    classes_of(line); // reads looks_
    text_->set_shown(line);
    std::vector<LineLooks::Look>& parts = looks_.looks;
    if (parts.empty()) {
        return;
    }
    const std::string text = line_text(buffer_, line);
    int byte = static_cast<int>(text.size());
    const auto back_to = [&](GtkTextIter* at, int place) {
        gtk_text_iter_backward_chars(
            at, static_cast<int>(g_utf8_strlen(text.data() + place, byte - place)));
        byte = place;
    };
    GtkTextIter from;
    gtk_text_buffer_get_iter_at_line(buffer_, &from, line);
    if (gtk_text_iter_ends_line(&from) == FALSE) {
        gtk_text_iter_forward_to_line_end(&from);
    }
    for (std::size_t i = parts.size(); i > 0; --i) {
        const LineLooks::Look& part = parts[i - 1];
        const int end = std::min(part.end, byte);
        GtkTextTag* tag = end > part.start ? tag_of(part.look) : nullptr;
        if (tag != nullptr) {
            back_to(&from, end);
            GtkTextIter to = from;
            back_to(&from, part.start);
            gtk_text_buffer_apply_tag(buffer_, tag, &from, &to);
        }
    }
}

// The lowest priority: every other tag of the buffer goes over the colours.
GtkTextTag* TextColours::tag_of(LookId look) {
    const auto known = tags_.find(look);
    if (known != tags_.end()) {
        return known->second;
    }
    TextStyle style;
    for (const std::string& name : text_->highlighter().styles(look)) {
        const TextStyle* one = scheme_->find(name, text_->highlighter().language());
        if (one != nullptr) {
            style = style.under(*one);
        }
    }
    GtkTextTag* tag = nullptr;
    if (!style.empty()) {
        tag = gtk_text_buffer_create_tag(buffer_, nullptr, nullptr); // the table's
        gtk_text_tag_set_priority(tag, 0);
        set_tag_style(tag, style);
    }
    tags_.emplace(look, tag);
    return tag;
}

} // namespace vermilion::ui
