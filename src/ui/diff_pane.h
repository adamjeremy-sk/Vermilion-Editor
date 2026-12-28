// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// One pane of the diff window: a view of our own text with the colours of a comparison.

#pragma once

#include <gtk/gtk.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/diff_fill.h"
#include "core/diff_job.h"
#include "core/diff_rows.h"
#include "core/editor_look.h"
#include "core/language_list.h"
#include "core/style_scheme.h"
#include "flow/search_session.h"
#include "gtkx/object_ptr.h"
#include "gtkx/signal.h"
#include "text/own_text.h"
#include "ui/diff_gutter.h"
#include "ui/own_colours.h"
#include "ui/own_view.h"

namespace vermilion::ui {

// The names of the pane's click and pointer controllers on its view, so a test can find them.
inline constexpr char kDiffPaneClickController[] = "diff-pane-click";
inline constexpr char kDiffPaneMotionController[] = "diff-pane-motion";

// What a pane paints beside its text: the runs of rows that have a colour (as shade_runs() gives
// them) and the colour of each RowShade, indexed by its value (the entry of None is never used).
// The band is the current change: the rows band_begin to band_end (not included) take the colour of
// their shade from `band` instead of `colours`; there is no band while the two are equal.
struct DiffPaint {
    std::vector<ShadeRun> runs;
    std::array<GdkRGBA, kRowShadeCount> colours{};
    std::size_t band_begin = 0;
    std::size_t band_end = 0;
    std::array<GdkRGBA, kRowShadeCount> band{};
};

// One side of the diff window (amendment A11): a scrolled window holding a view of our own text
// (ui/own_view.h) that shows one pane text of a DiffReport (core/diff_job.h) with the colours of
// its rows. Row r is line r of the text, one row high: the view never wraps. It has a gutter with
// the numbers of its side's lines and, when they are shown, the buttons of the choices
// (ui/diff_gutter.h), and carries the class kEditorFontClass (ui/font_css.h), so it has the
// editor's font. Main loop only.
//
// The folds (amendments A1 and A13): the rows of a closed fold are hidden, and its marker row
// stands for them; of an open one the marker row is hidden. A text is shown folded; folds open
// alone (open_fold) or all at once (show_all_folds). A click on the marker row of a closed fold
// calls the fold listener, and the pointer is a hand over such a row; the pane opens nothing by
// itself, so its owner can open the fold in both panes.
//
// Over the colours of the rows lie those of the code (set_syntax_file(), design item 17), the words
// that differ and the matches of a search, and over all what is selected. A marker row has none of
// the code's.
class DiffPane {
public:
    // An empty pane for `side`, in the light colours until apply_look(). The view gets a click
    // controller (primary button, named kDiffPaneClickController; its "released" calls click_at())
    // and a pointer controller (named kDiffPaneMotionController; "motion" calls hover_at(), "leave"
    // puts the text pointer back).
    explicit DiffPane(PaneSide side);
    // Drops a text that waits (its `done` is never called). The view may live on in a parent after
    // the pane is gone: then it shows an empty text of its own.
    ~DiffPane();

    DiffPane(const DiffPane&) = delete;
    DiffPane& operator=(const DiffPane&) = delete;

    // The scrolled window (the pane holds a reference; a parent takes its own).
    GtkWidget* widget() const { return scrolled_.get(); }
    // The view inside it (borrowed: the scrolled window owns it), and its text.
    GtkWidget* view() const { return view_; }
    OwnText& text() { return *text_; }
    const OwnText& text() const { return *text_; }

    // The colours of a scheme, on what is shown now and later, and the width of a tab. The
    // current-line band, the auto-indent and the bracket shading of the look are not used, nor its
    // font (the class gives it).
    void apply_look(const EditorLook& look);

    // The language of the texts shown from the next show() on: language_of_file(file)
    // (ui/languages.h, as the editor guesses it), none (plain text) when nothing matches or
    // `file` is empty. The text shown now keeps its language.
    void set_syntax_file(const std::string& file);

    // Shows `text` (UTF-8: the rows joined by LF, as DiffReport gives a pane text, so row r is
    // line r) with the colours of the rows of `layout` on this pane's side and its folds, all
    // closed. First drops a text that waits (its `done` is never called). The pane is empty at
    // once; the text comes from an idle call, and then `done` (may be empty) is called, last: it
    // may call show() or clear() again, but must not destroy the pane. `done` is never called from
    // inside show(), not even for an empty text.
    //
    // `behind` true: the pane goes on showing what it shows until the owner calls attach(), after
    // `done`, so that both panes change at once and nothing flickers when a comparison is made
    // again after a choice.
    void show(std::string text, const DiffLayout& layout, std::function<void()> done,
              bool behind = false);
    void attach();

    // The words to mark in the text of the next show(), whose rows they name, in row order.
    void set_marks(std::vector<RowMark> marks) { marks_ = std::move(marks); }

    DiffGutter& gutter() { return *gutter_; }

    // Drops a text that waits (its `done` is never called), then shows an empty one, no colours, no
    // band and no folds.
    void clear();

    // The band of the current change: the rows `begin` to `end` (not included) are painted in the
    // band colours of their shades; begin == end takes the band away. The band stays until the next
    // set_band(), show() or clear().
    void set_band(std::size_t begin, std::size_t end);

    // Scrolls the view so that `row` (a row past the last is the last row) is a quarter of the way
    // down the pane and the start of its line is in view. From an idle callback of G_PRIORITY_LOW,
    // when the pane has its size. A call while a scroll waits replaces its row; show(), clear() and
    // the pane's destruction cancel it.
    void scroll_to_row(std::size_t row);

    // Puts the cursor at the start of `row`, and with it nothing is selected.
    void put_cursor(std::size_t row);

    // True while a scroll of scroll_to_row() waits to run.
    bool scrolling() const { return scroll_source_ != 0; }

    // True from show() until the text is there (just before its `done`) or is dropped.
    bool filling() const { return fill_source_ != 0; }

    // The number of folds of the text shown; 0 while another one waits, unless it does so behind,
    // and after clear().
    std::size_t fold_count() const { return folds_.size(); }
    // True while every fold is shown (show_all_folds(true)); false after show(), clear() and
    // show_all_folds(false).
    bool folds_shown() const { return all_shown_; }
    // True when fold `index` (below fold_count()) shows its rows: every fold is shown, or it was
    // opened alone; false for an index not below fold_count().
    bool fold_open(std::size_t index) const;
    // Opens fold `index` alone: its rows show, its marker hides. Does nothing when `index` is not
    // below fold_count() or the fold is already open.
    void open_fold(std::size_t index);
    // Show All (`all` true): every fold shows its rows and every marker hides. `all` false folds
    // every fold again, those opened alone too. Does nothing while fold_count() is 0.
    void show_all_folds(bool all);
    // `clicked` (may be empty; replaces the one set before) is called with the index of a fold
    // when its marker row is clicked while it is closed. It may open folds, but must not destroy
    // the pane.
    void set_fold_listener(std::function<void(std::size_t)> clicked);
    // What a click at (`x`, `y`) does, in the view's widget coordinates: nothing (false) while
    // something is selected (a drag that selected text is not a click); otherwise, when the row
    // there is the marker row of a closed fold, calls the fold listener with its index and returns
    // true; false for any other place.
    bool click_at(double x, double y);
    // The pointer at (`x`, `y`), in the view's widget coordinates: "pointer" (a hand) over the
    // marker row of a closed fold, "text" anywhere else.
    void hover_at(double x, double y);
    // True while the pointer is a hand (the last hover_at() found a closed fold's marker row).
    bool pointer_on_marker() const { return pointer_on_marker_; }

    // The text for a search, which finds nothing in rows that are folded away; the matches are
    // shown here. The same one as long as the pane lives.
    SearchedText searched() const;

    // What the view is asked to paint, and the colour of a marker row's text; and what lies over
    // the colour of a row. (For the tests.)
    const DiffPaint& paint() const { return paint_; }
    const GdkRGBA& marker_text() const { return marker_text_; }
    void marks_of(int row, std::vector<OwnViewMark>& marks);
    const LanguageInfo* language() const { return colours_->language(); }
    const StyleScheme* scheme() const { return scheme_.get(); }
    PangoAttrList* letters_of(int row); // the caller frees it

private:
    // A text that waits to be shown, with all that belongs to it.
    struct Next {
        std::string text;
        std::vector<ShadeRun> runs;
        std::vector<DiffFold> folds;
        std::vector<RowMark> marks;
        std::vector<std::uint32_t> numbers;
        bool ready = false; // it waits for attach()
        bool behind = false;
    };
    class Search; // shows a search's matches

    void take(Next next);
    void filled();
    void drop_next();
    void show_empty();
    void scroll_now();
    void stop_scroll();
    void fold(const DiffFold& fold, bool open);
    // The fold whose marker row is `row`, when it is closed; fold_count() otherwise.
    std::size_t closed_marker(int row) const;
    std::size_t closed_marker_at(double x, double y) const;
    const GdkRGBA* ground_of(int row);
    void set_pointer(bool hand);

    PaneSide side_;
    gtkx::ObjectPtr<GtkWidget> scrolled_;
    std::shared_ptr<OwnText> text_; // the view keeps it, too
    GtkWidget* view_ = nullptr;     // owned by scrolled_
    std::unique_ptr<OwnColours> colours_;
    std::unique_ptr<DiffGutter> gutter_;
    std::shared_ptr<Search> search_;
    std::shared_ptr<const StyleScheme> scheme_; // the look's; null before apply_look()
    const LanguageInfo* language_ = nullptr;    // of set_syntax_file(); null: plain text

    std::optional<Next> next_;
    std::vector<RowMark> marks_; // for the next show()
    std::function<void()> done_;
    guint fill_source_ = 0;
    std::size_t scroll_row_ = 0; // the row of the scroll that waits
    guint scroll_source_ = 0;

    // Of the text shown.
    DiffPaint paint_;
    GdkRGBA marker_text_{};
    GdkRGBA word_{};
    std::vector<RowMark> words_;
    std::vector<DiffFold> folds_;
    std::vector<std::size_t> opened_; // alone, in order
    bool all_shown_ = false;

    std::function<void(std::size_t)> fold_listener_;
    bool pointer_on_marker_ = false;
    // Declared last, so they are disconnected first; the controllers belong to the view.
    gtkx::SignalConnection click_signal_;
    gtkx::SignalConnection motion_signal_;
    gtkx::SignalConnection leave_signal_;
};

} // namespace vermilion::ui
