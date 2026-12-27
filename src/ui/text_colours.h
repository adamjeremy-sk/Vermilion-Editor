// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The colours of the text in a GtkTextBuffer: its language, its scheme, and the tags that show
// them.

#pragma once

#include <gtk/gtk.h>

#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <vector>

#include "core/highlight_text.h"
#include "core/language_list.h"
#include "core/style_scheme.h"
#include "gtkx/signal.h"

namespace vermilion::ui {

// Gives a tag what the style sets, and nothing else.
void set_tag_style(GtkTextTag* tag, const TextStyle& style);

// The text is read line by line as core/highlight_text.h does it: what is in view when it is drawn,
// the rest while the program has nothing else to do. Only lines that come into view get tags. An
// edit costs next to nothing here, however many come in a row: they are put together, and the lines
// are read again at the next drawing or the next idle moment. Main loop only.
class TextColours {
public:
    // Those of `buffer`, made when they are first asked for; they go when the buffer goes.
    static TextColours& of(GtkTextBuffer* buffer);

    explicit TextColours(GtkTextBuffer* buffer);
    ~TextColours();

    TextColours(const TextColours&) = delete;
    TextColours& operator=(const TextColours&) = delete;

    // Null (plain text) at first. The language stays where it is: in ui/languages.h's list.
    void set_language(const LanguageInfo* language);
    const LanguageInfo* language() const { return language_; }

    // Null at first: nothing is coloured.
    void set_scheme(std::shared_ptr<const StyleScheme> scheme);
    const StyleScheme* scheme() const { return scheme_.get(); }

    // Whether there is anything to read: a language, and its file is right.
    bool reads() const { return text_ != nullptr; }

    // Shows the lines `first` to `last` as they are to look, for a view that is going to draw them:
    // before it does, because GTK lays them out again. What cannot be read in a few milliseconds
    // comes soon after: false, when that is some of them.
    bool show(int first, int last);
    // For the drawing itself: when one of the lines is not as it is to look after all, the view is
    // drawn again soon.
    void check(int first, int last);

    // Reads on until `line` is known, for `limit_us` at most; whether it is.
    bool read_to(int line, std::int64_t limit_us);
    // Reads and shows the lines `first` to `last`, however long it takes.
    // Works for `limit_us` at most and returns how many of them have theirs now; the rest is for
    // another call. Without a limit all of them, at once.
    int finish(int first, int last,
               std::int64_t limit_us = std::numeric_limits<std::int64_t>::max() / 2);

    // Shows a part of the text as something wrong ("def:error"), over its colours, in every scheme.
    void mark_wrong(const GtkTextIter& start, const GtkTextIter& end);

    // The parts of a line that are something else than plain text (LanguageClass), in bytes, once
    // the line is known; none before. They hold until the next call or the next edit.
    const std::vector<LineLooks::Classes>& classes_of(int line);
    // The classes of the character at `at`.
    std::uint8_t classes_at(const GtkTextIter& at);

    // What to run after set_language(), and for lines (from the first up to the second) whose
    // classes may be others than before because of an edit further up. One at a time.
    void listen(std::function<void()> language, std::function<void(int, int)> lines);

private:
    void restart();
    void note_edit(int first, int removed, int added);
    void take_edits();
    void tell_reread();
    void show_in_view();
    void schedule(bool soon);
    void work();
    void clear_tags();
    void style_wrong();
    void paint(int first, int last);
    void paint_line(int line);
    GtkTextTag* tag_of(LookId look);

    GtkTextBuffer* buffer_; // borrowed: this object goes with it
    const LanguageInfo* language_ = nullptr;
    std::shared_ptr<const StyleScheme> scheme_;
    std::unique_ptr<HighlightText> text_; // null: nothing to colour
    std::map<LookId, GtkTextTag*> tags_;  // the buffer's; null for a look that sets nothing
    GtkTextTag* wrong_ = nullptr;         // the buffer's, once mark_wrong() was called
    int lines_ = 1;                       // the buffer's lines, with the edits that wait
    // The edits that text_ has not heard of: these lines are gone, and these stand there now.
    int edit_first_ = 0;
    int edit_removed_ = 0;
    int edit_added_ = 0;  // 0 with edit_removed_ 0: none wait
    int wanted_ = -1;     // the last line of the view that is still to be read
    LineLooks looks_;     // of the line that was asked for last,
    int looks_line_ = -1; // which is this one
    guint source_ = 0;
    bool source_soon_ = false;
    bool told_stopped_ = false; // tell_stopped_language(), once for each language
    std::function<void()> language_changed_;
    std::function<void(int, int)> lines_reread_;
    gtkx::SignalConnection inserted_;
    gtkx::SignalConnection deleted_;
};

} // namespace vermilion::ui
