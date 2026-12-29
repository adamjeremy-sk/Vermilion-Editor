// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The diff pane: its view, the text that comes from the main loop, and its look.

#include "ui/diff_pane.h"

#include <algorithm>
#include <utility>

#include "core/text_matches.h"
#include "ui/diff_colours.h"
#include "ui/editor_scheme.h"
#include "ui/font_css.h"
#include "ui/languages.h"
#include "ui/row_scroll.h"
#include "ui/view_clipboard.h"

namespace vermilion::ui {

// The matches of a search in the pane, and what it must not find.
class DiffPane::Search : public SearchView {
public:
    explicit Search(const DiffPane& pane) : pane_(&pane) {}

    void show_matches(const std::vector<TextMatch>* matches) override {
        matches_ = matches;
        if (pane_ != nullptr) {
            gtk_widget_queue_draw(pane_->view());
        }
    }

    // The rows of closed folds and the marker rows of open ones, with their line breaks.
    std::vector<TextMatch> hidden() const override {
        std::vector<TextMatch> out;
        if (pane_ == nullptr) {
            return out;
        }
        const OwnText& text = pane_->text();
        for (std::size_t index = 0; index < pane_->folds_.size(); ++index) {
            const DiffFold& fold = pane_->folds_[index];
            const bool open = pane_->fold_open(index);
            const std::size_t first = open ? fold.marker : fold.begin;
            const std::size_t last = open ? fold.marker + 1 : fold.end;
            out.push_back({text.line_start(static_cast<int>(first)),
                           text.line_start(static_cast<int>(last))});
        }
        return out;
    }

    // Adds the matches in a row. Those that touch are one.
    void add(int row, const GdkRGBA& colour, std::vector<OwnViewMark>& marks) const {
        if (matches_ == nullptr || matches_->empty()) {
            return;
        }
        constexpr std::size_t kMostInRow = 200;
        const int start = pane_->text().line_start(row);
        const int end = pane_->text().line_start(row + 1);
        auto match = std::upper_bound(matches_->begin(), matches_->end(), start,
                                      [](int at, const TextMatch& one) { return at < one.end; });
        const std::size_t before = marks.size();
        for (; match != matches_->end() && match->start < end; ++match) {
            const int from = std::max(match->start, start) - start;
            const int to = std::min(match->end, end) - start;
            if (marks.size() > before && marks.back().to == from) {
                marks.back().to = to;
            } else if (marks.size() - before < kMostInRow) {
                marks.push_back({from, to, colour});
            } else {
                break;
            }
        }
    }

    void pane_goes() { pane_ = nullptr; }

private:
    const DiffPane* pane_; // null once it is gone: a search may keep this object
    const std::vector<TextMatch>* matches_ = nullptr;
};

// The scrolled window is floating from gtk_scrolled_window_new() and adopt_floating sinks it
// into scrolled_; the view is floating too, and the scrolled window sinks it when it becomes its
// child.
DiffPane::DiffPane(PaneSide side)
    : side_(side), scrolled_(gtkx::ObjectPtr<GtkWidget>::adopt_floating(gtk_scrolled_window_new())),
      text_(std::make_shared<OwnText>()) {
    view_ = own_view_new(*text_);
    // The view can outlive the pane, and its text has to outlive the view.
    g_object_set_data_full(
        G_OBJECT(view_), "vermilion-diff-text", new std::shared_ptr<OwnText>(text_),
        [](gpointer text) { delete static_cast<std::shared_ptr<OwnText>*>(text); });
    own_view_set_wrap(view_, false);
    gtk_widget_add_css_class(view_, "monospace");
    gtk_widget_add_css_class(view_, kEditorFontClass);
    colours_ = std::make_unique<OwnColours>(
        *text_, [this](int first, int last) { own_view_look_again(view_, first, last); });
    search_ = std::make_shared<Search>(*this);
    gutter_ = std::make_unique<DiffGutter>(view_);
    paint_.colours = diff_shade_colours(nullptr, false);
    paint_.band = diff_band_colours(nullptr, false);
    marker_text_ = diff_marker_text_fallback(false);
    word_ = diff_word_colour(false);
    OwnViewLooks looks;
    looks.prepare = [this](int first, int last) { colours_->prepare(first, last); };
    looks.letters = [this](int row) { return letters_of(row); };
    looks.marks = [this](int row, int, int, std::vector<OwnViewMark>& marks) {
        marks_of(row, marks);
    };
    looks.ground = [this](int row) { return ground_of(row); };
    own_view_set_looks(view_, std::move(looks));
    own_view_clipboard(view_).set_given(
        [this](int row) { return gutter_->number_at(static_cast<std::size_t>(row)) != 0; });
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_.get()), GTK_POLICY_AUTOMATIC,
                                   GTK_POLICY_AUTOMATIC);
    gtk_widget_set_hexpand(scrolled_.get(), TRUE);
    gtk_widget_set_vexpand(scrolled_.get(), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_.get()), view_);
    // The controllers belong to the view; the pane disconnects from them before it goes.
    GtkGesture* click = gtk_gesture_click_new(); // floating; the view owns it from the add
    gtk_event_controller_set_name(GTK_EVENT_CONTROLLER(click), kDiffPaneClickController);
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_PRIMARY);
    gtk_widget_add_controller(view_, GTK_EVENT_CONTROLLER(click));
    click_signal_ = gtkx::connect<void(GtkGestureClick*, int, double, double)>(
        click, "released", [this](GtkGestureClick*, int, double x, double y) { click_at(x, y); });
    GtkEventController* motion = gtk_event_controller_motion_new(); // floating; the view owns it
    gtk_event_controller_set_name(motion, kDiffPaneMotionController);
    gtk_widget_add_controller(view_, motion);
    motion_signal_ = gtkx::connect<void(GtkEventControllerMotion*, double, double)>(
        motion, "motion",
        [this](GtkEventControllerMotion*, double x, double y) { hover_at(x, y); });
    leave_signal_ = gtkx::connect<void(GtkEventControllerMotion*)>(
        motion, "leave", [this](GtkEventControllerMotion*) { set_pointer(false); });
}

DiffPane::~DiffPane() {
    drop_next();
    stop_scroll();
    search_->pane_goes();
    own_view_clipboard(view_).set_given(nullptr);
    gutter_.reset();
    own_view_set_looks(view_, {});
    colours_.reset();
    text_->load({});
}

SearchedText DiffPane::searched() const {
    return {text_, search_};
}

void DiffPane::apply_look(const EditorLook& look) {
    const std::shared_ptr<const StyleScheme> scheme = editor_scheme(look.dark);
    set_scheme_class(view_, scheme_.get(), *scheme);
    scheme_ = scheme;
    gutter_->set_look(*scheme_);
    colours_->set_scheme(scheme_);
    paint_.colours = diff_shade_colours(scheme_.get(), look.dark);
    paint_.band = diff_band_colours(scheme_.get(), look.dark);
    marker_text_ = diff_marker_text_colour(scheme_.get(), look.dark);
    word_ = diff_word_colour(look.dark);
    own_view_set_tab_width(view_, look.tab_width);
    own_view_look_again(view_, 0, text_->state().lines()); // the marker rows too
    gutter_->measure();
}

void DiffPane::set_syntax_file(const std::string& file) {
    language_ = language_of_file(file);
}

void DiffPane::show(std::string text, const DiffLayout& layout, std::function<void()> done,
                    bool behind) {
    Next next;
    next.text = std::move(text);
    next.runs = shade_runs(layout, side_);
    next.folds = layout.folds;
    next.marks = std::exchange(marks_, {});
    next.numbers = DiffGutter::numbers_of(layout, side_);
    next.behind = behind;
    drop_next();
    if (!behind) {
        show_empty();
    }
    next_ = std::move(next);
    done_ = std::move(done);
    // this is safe: the pane removes the source before it dies; the priority is below GTK's
    // redraw, so the empty pane is seen first.
    fill_source_ = g_idle_add_full(
        G_PRIORITY_DEFAULT_IDLE,
        [](gpointer pane) -> gboolean {
            static_cast<DiffPane*>(pane)->filled();
            return G_SOURCE_REMOVE;
        },
        this, nullptr);
}

void DiffPane::filled() {
    fill_source_ = 0; // a done that calls show() sets a new source, so this comes before it
    next_->ready = true;
    if (!next_->behind) {
        attach();
    }
    const std::function<void()> done = std::exchange(done_, nullptr);
    if (done) {
        done();
    }
}

void DiffPane::attach() {
    if (!next_.has_value() || !next_->ready) {
        return;
    }
    if (next_->behind) {
        show_empty();
    }
    take(*std::exchange(next_, std::nullopt));
}

void DiffPane::take(Next next) {
    colours_->set_language(nullptr); // the old one would read the new text first
    text_->load(next.text);
    paint_.runs = std::move(next.runs);
    words_ = std::move(next.marks);
    folds_ = std::move(next.folds);
    for (const DiffFold& one : folds_) {
        fold(one, false);
    }
    colours_->set_language(language_);
    gutter_->set_numbers(std::move(next.numbers));
    gtk_widget_queue_allocate(view_);
}

void DiffPane::clear() {
    drop_next();
    show_empty();
}

void DiffPane::drop_next() {
    if (fill_source_ != 0) {
        g_source_remove(fill_source_);
        fill_source_ = 0;
    }
    next_.reset();
    done_ = nullptr; // it is never called
}

void DiffPane::show_empty() {
    stop_scroll();
    text_->load({});
    own_view_scroll(view_).put_at_top({0, 0});
    if (GtkAdjustment* across = own_view_scroll(view_).adjustment(GTK_ORIENTATION_HORIZONTAL)) {
        gtk_adjustment_set_value(across, 0);
    }
    paint_.runs.clear();
    paint_.band_begin = 0;
    paint_.band_end = 0;
    words_.clear();
    folds_.clear();
    opened_.clear();
    all_shown_ = false;
    gutter_->set_numbers({});
    gutter_->show_choices({}, {}, false);
    set_pointer(false);
}

void DiffPane::set_band(std::size_t begin, std::size_t end) {
    paint_.band_begin = begin;
    paint_.band_end = end;
    gtk_widget_queue_draw(view_);
}

void DiffPane::put_cursor(std::size_t row) {
    const int at = text_->line_start(static_cast<int>(row));
    text_->select({at, at});
}

void DiffPane::scroll_to_row(std::size_t row) {
    scroll_row_ = row;
    if (scroll_source_ == 0) {
        // this is safe: the pane removes the source before it dies.
        scroll_source_ = g_idle_add_full(
            G_PRIORITY_LOW,
            [](gpointer data) -> gboolean {
                auto* pane = static_cast<DiffPane*>(data);
                pane->scroll_source_ = 0;
                pane->scroll_now();
                return G_SOURCE_REMOVE;
            },
            this, nullptr);
    }
}

void DiffPane::scroll_now() {
    TextLayout& layout = own_view_layout(view_);
    RowScroll& scroll = own_view_scroll(view_);
    const auto last = static_cast<std::size_t>(layout.lines()) - 1;
    const int row = static_cast<int>(std::min(scroll_row_, last));
    scroll.put_at_top(layout.moved({row, 0}, -(scroll.whole_rows() / 4)));
    gtk_adjustment_set_value(scroll.adjustment(GTK_ORIENTATION_HORIZONTAL), 0);
}

void DiffPane::stop_scroll() {
    if (scroll_source_ != 0) {
        g_source_remove(scroll_source_);
        scroll_source_ = 0;
    }
}

PangoAttrList* DiffPane::letters_of(int row) {
    if (closed_marker(row) >= folds_.size()) {
        return colours_->letters(row);
    }
    const auto part = [](float value) { return static_cast<guint16>(value * 65535.0F + 0.5F); };
    PangoAttrList* list = pango_attr_list_new();
    pango_attr_list_insert(list, pango_attr_foreground_new(part(marker_text_.red),
                                                           part(marker_text_.green),
                                                           part(marker_text_.blue)));
    return list;
}

void DiffPane::marks_of(int row, std::vector<OwnViewMark>& marks) {
    if (closed_marker(row) >= folds_.size()) {
        colours_->marks(row, marks);
    }
    const auto at = static_cast<std::size_t>(row);
    auto word = std::lower_bound(words_.begin(), words_.end(), at,
                                 [](const RowMark& one, std::size_t of) { return one.row < of; });
    for (; word != words_.end() && word->row == at; ++word) {
        marks.push_back({static_cast<int>(word->begin), static_cast<int>(word->end), word_});
    }
    constexpr GdkRGBA kYellow{1.0F, 1.0F, 0.47F, 1.0F};
    search_->add(row, scheme_colour(scheme_.get(), "search-match", &TextStyle::background, kYellow),
                 marks);
}

const GdkRGBA* DiffPane::ground_of(int row) {
    const auto at = static_cast<std::size_t>(row);
    const RowShade shade = shade_at(paint_.runs, at);
    if (shade == RowShade::None) {
        return colours_->ground(row);
    }
    const bool in_band = at >= paint_.band_begin && at < paint_.band_end;
    return &(in_band ? paint_.band : paint_.colours)[static_cast<std::size_t>(shade)];
}

} // namespace vermilion::ui
