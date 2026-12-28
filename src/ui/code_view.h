// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A GtkTextView for code: colours, line numbers, the current line's band, tabs, indenting, and the
// keys that go with them. The editor's view and the Compare window's are made from it.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/style_scheme.h"
#include "flow/text_words.h"
#include "gtkx/signal.h"
#include "ui/cursor_arrival.h"
#include "ui/line_numbers.h"
#include "ui/text_gutter.h"
#include "ui/text_of_buffer.h"

G_DECLARE_DERIVABLE_TYPE(VermilionCodeView, vermilion_code_view, VERMILION, CODE_VIEW, GtkTextView)

// A class made from it chains its snapshot_layer up first: the band of the current line is lowest.
struct _VermilionCodeViewClass {
    GtkTextViewClass parent_class;
};

namespace vermilion::ui {

// What a code view can do beyond GtkTextView. The colours of its text are the buffer's
// (ui/text_colours.h); the view shows them for the lines in view when it is drawn.
//
// Keys, besides GTK's: Tab and Shift+Tab indent (Tab with less than a line selected types a tab or
// spaces); Return indents the new line as the one before; Ctrl+Backspace takes the blanks before
// the cursor in one go; words are those of flow/word_moves.h, "one_two" is one; Alt with Up and
// Down moves lines, with Left and Right a word; Alt+Shift with the arrows, Page Up, Page Down, Home
// and End scrolls; Ctrl+% goes to the other bracket; Ctrl+Shift+X counts the number at the cursor
// down. Main loop only.
class CodeView {
public:
    // Of a widget that is a VermilionCodeView.
    static CodeView& of(GtkWidget* view);

    explicit CodeView(GtkTextView* view);
    ~CodeView();

    CodeView(const CodeView&) = delete;
    CodeView& operator=(const CodeView&) = delete;

    // The colours of the whole view: its ground and text, the cursor, the numbers, the band.
    void set_scheme(std::shared_ptr<const StyleScheme> scheme);
    const StyleScheme* scheme() const { return scheme_.get(); }

    // From 1 to 32; 8 at first.
    void set_tab_width(int width);
    int tab_width() const { return tab_width_; }
    // What Tab types, and what an indentation is made of. Off at first: a tab.
    void set_types_spaces(bool on) { types_spaces_ = on; }
    bool types_spaces() const { return types_spaces_; }
    void set_auto_indent(bool on) { auto_indent_ = on; }
    bool auto_indent() const { return auto_indent_; }

    // A band behind the cursor's line, while the window has the focus and nothing is selected.
    void set_current_line(bool on);
    bool current_line() const { return current_line_; }

    void set_line_numbers(bool on);
    bool line_numbers() const { return numbers_shown_; }
    // Other columns in the place of the line numbers (borrowed, as in ui/text_gutter.h); none
    // takes the gutter away.
    void set_columns(std::vector<GutterColumn*> columns);
    GtkWidget* gutter() const { return gutter_; } // null without one

    // The column of a place, from 0, as wide as the tabs before it are shown.
    int column_of(const GtkTextIter& at) const;

    // The commands behind the keys. Nothing happens in a view that is read-only.
    void move_lines(bool down);

    // Colours the lines in view before they are drawn next: after a change of the text's colours.
    void show_soon();

    // What Ctrl+Space does.
    void set_completion(std::function<void()> open) { open_completion_ = std::move(open); }

    // Sees to it that a scroll to a place comes there (bring_into_view in ui/cursor_arrival.h).
    CursorArrival& arrival() { return arrival_; }

    // `run` is called when the view goes, before GTK takes its children from it: a popover on the
    // view has to be gone by then. One at a time.
    void set_going(std::function<void()> run) { going_ = std::move(run); }

private:
    friend struct CodeViewKeys;  // code_view_keys.cpp
    friend struct CodeViewClass; // code_view.cpp: GTK's functions of the class

    void take_buffer();
    void css_changed();
    void set_tabs();
    struct LineRange {
        int first = 0;
        int last = 0;
    };
    // The lines in view, with one more on each side.
    std::vector<LineRange> lines_in_view() const;
    void measure_row();
    bool gutter_is_old(const std::vector<LineRange>& in_view);
    void show_colours();
    void mind_selection();
    void mind_selection_soon();
    void take_adjustment();
    void mend_offset();
    void draw_band(GtkSnapshot* snapshot);
    bool band_wanted() const;
    void add_keys();
    void add_colour_drop();
    void take_text_drop();
    gboolean drop_text(GtkDropTarget* target, const char* text);
    bool editable() const;
    // Ctrl+Left and Ctrl+Right, with Shift to select; in a line that runs from right to left the
    // arrows change places.
    void move_by_words(int count, bool extend_selection);
    // Ctrl+Delete and Ctrl+Backspace.
    void delete_words(int count);
    int place_after_words(int from, int count);
    TextWords& words(); // for one command: what is folded may be other lines at the next
    void show_cursor();

    GtkTextView* view_; // borrowed: this object goes with it
    CursorArrival arrival_{view_};
    std::shared_ptr<const StyleScheme> scheme_;
    int tab_width_ = 8;
    std::unique_ptr<TextOfBuffer> text_; // the buffer's
    bool words_asked_ = false;           // what words_ knows of folds is old
    std::unique_ptr<TextWords> words_;   // of text_, for the keys
    int row_height_ = 1;                 // in the view's font
    bool types_spaces_ = false;
    bool auto_indent_ = false;
    bool current_line_ = false;
    bool numbers_shown_ = false;
    std::optional<GdkRGBA> band_;
    std::optional<GdkRGBA> number_band_;
    LineNumbers numbers_;
    GtkWidget* gutter_ = nullptr; // the view's child
    std::vector<int> beside_;     // what the gutter was drawn beside, for gutter_is_old()
    std::string committed_;       // the text that went in last, for the keys
    std::function<void()> open_completion_;
    std::function<void()> going_;
    gtkx::SignalConnection buffer_set_;
    gtkx::SignalConnection inserting_;
    gtkx::SignalConnection changed_;
    gtkx::SignalConnection selected_;
    bool plain_selection_ = false; // mind_selection()
    guint selection_tick_ = 0;
    gtkx::SignalConnection key_pressed_;
    gtkx::SignalConnection key_released_;
    gtkx::SignalConnection text_dropped_;
    gtkx::SignalConnection adjustment_set_;
    gtkx::SignalConnection scrolled_;
    gtkx::SignalConnection resized_;
    gtkx::SignalConnection cursor_moved_;
    guint soon_ = 0;
    bool drawing_ = false;
    bool draw_again_ = false;
};

} // namespace vermilion::ui
