// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The class VermilionCodeView, and CodeView's look: scheme, tabs, gutter, band, colours in view.

#include "ui/code_view.h"

#include <algorithm>
#include <utility>

#include "flow/code_edit.h"
#include "flow/word_moves.h"
#include "ui/code_view_keys.h"
#include "ui/editor_scheme.h"
#include "ui/hidden_text.h"
#include "ui/pango_words.h"
#include "ui/text_colours.h"
#include "ui/view_rows.h"

struct VermilionCodeViewPrivate {
    vermilion::ui::CodeView* code;
};

G_DEFINE_TYPE_WITH_PRIVATE(VermilionCodeView, vermilion_code_view, GTK_TYPE_TEXT_VIEW)

namespace vermilion::ui {

CodeView& CodeView::of(GtkWidget* view) {
    auto* priv = static_cast<VermilionCodeViewPrivate*>(
        vermilion_code_view_get_instance_private(VERMILION_CODE_VIEW(view)));
    return *priv->code;
}

struct CodeViewClass {
    static GtkTextViewClass* parent() {
        return GTK_TEXT_VIEW_CLASS(vermilion_code_view_parent_class);
    }

    // The gutter is drawn again whenever the text is, because it shows the same lines.
    static void snapshot(GtkWidget* widget, GtkSnapshot* snapshot) {
        CodeView& code = CodeView::of(widget);
        code.mend_offset();
        const std::vector<CodeView::LineRange> in_view = code.lines_in_view();
        for (const CodeView::LineRange& lines : in_view) {
            TextColours::of(gtk_text_view_get_buffer(GTK_TEXT_VIEW(widget)))
                .check(lines.first, lines.last);
        }
        if (code.gutter_ != nullptr && code.gutter_is_old(in_view)) {
            gtk_widget_queue_draw(code.gutter_);
        }
        code.drawing_ = true;
        GTK_WIDGET_CLASS(parent())->snapshot(widget, snapshot);
        code.drawing_ = false;
    }

    static void snapshot_layer(GtkTextView* view, GtkTextViewLayer layer, GtkSnapshot* snapshot) {
        if (layer == GTK_TEXT_VIEW_LAYER_BELOW_TEXT) {
            CodeView::of(GTK_WIDGET(view)).draw_band(snapshot);
        }
    }

    static void css_changed(GtkWidget* widget, GtkCssStyleChange* change) {
        GTK_WIDGET_CLASS(parent())->css_changed(widget, change);
        CodeView::of(widget).css_changed();
    }

    static void dispose(GObject* object) {
        const std::function<void()> run =
            std::exchange(CodeView::of(GTK_WIDGET(object)).going_, {});
        if (run) {
            run();
        }
        G_OBJECT_CLASS(parent())->dispose(object);
    }

    static void finalize(GObject* object) {
        delete &CodeView::of(GTK_WIDGET(object));
        G_OBJECT_CLASS(parent())->finalize(object);
    }

    static void move_cursor(GtkTextView* view, GtkMovementStep step, int count,
                            gboolean extend_selection) {
        if (step == GTK_MOVEMENT_WORDS && gtk_text_view_get_cursor_visible(view) != FALSE) {
            CodeView::of(GTK_WIDGET(view)).move_by_words(count, extend_selection != FALSE);
            return;
        }
        parent()->move_cursor(view, step, count, extend_selection);
        // Without a cursor (the panes of Compare) only the view moves, and nothing is to follow.
        if (gtk_text_view_get_cursor_visible(view) != FALSE &&
            (step == GTK_MOVEMENT_PAGES || step == GTK_MOVEMENT_HORIZONTAL_PAGES)) {
            // GTK (gtk_text_view_scroll_pages) first asks for a scroll to where the cursor was.
            // While it still measures lines, that waits, and is done after the page was turned:
            // back again. A scroll to where the cursor is now takes its place.
            gtk_text_view_scroll_mark_onscreen(
                view, gtk_text_buffer_get_insert(gtk_text_view_get_buffer(view)));
        }
        GtkTextBuffer* text = gtk_text_view_get_buffer(view); // borrowed
        GtkTextIter place;
        if (gtk_text_view_get_cursor_visible(view) != FALSE) {
            gtk_text_buffer_get_iter_at_mark(text, &place, gtk_text_buffer_get_insert(text));
        } else if (step == GTK_MOVEMENT_BUFFER_ENDS && count > 0) {
            gtk_text_buffer_get_end_iter(text, &place);
        } else if (step == GTK_MOVEMENT_BUFFER_ENDS) {
            gtk_text_buffer_get_start_iter(text, &place);
        } else {
            return;
        }
        CodeView::of(GTK_WIDGET(view)).arrival_.see_to(place, {});
    }

    static void delete_from_cursor(GtkTextView* view, GtkDeleteType type, int count) {
        if (type == GTK_DELETE_WORD_ENDS) {
            CodeView::of(GTK_WIDGET(view)).delete_words(count);
            return;
        }
        parent()->delete_from_cursor(view, type, count);
    }

    static gboolean extend_selection(GtkTextView* view, GtkTextExtendSelection granularity,
                                     const GtkTextIter* location, GtkTextIter* start,
                                     GtkTextIter* end) {
        if (granularity == GTK_TEXT_EXTEND_SELECTION_WORD) {
            const PlaceRange word = word_around(CodeView::of(GTK_WIDGET(view)).words(),
                                                gtk_text_iter_get_offset(location));
            GtkTextBuffer* text = gtk_text_view_get_buffer(view); // borrowed
            gtk_text_buffer_get_iter_at_offset(text, start, word.from);
            gtk_text_buffer_get_iter_at_offset(text, end, word.to);
            return GDK_EVENT_STOP;
        }
        return parent()->extend_selection(view, granularity, location, start, end);
    }
};

} // namespace vermilion::ui

static void vermilion_code_view_class_init(VermilionCodeViewClass* klass) {
    using Own = vermilion::ui::CodeViewClass;
    G_OBJECT_CLASS(klass)->dispose = Own::dispose;
    G_OBJECT_CLASS(klass)->finalize = Own::finalize;
    GTK_WIDGET_CLASS(klass)->snapshot = Own::snapshot;
    GTK_WIDGET_CLASS(klass)->css_changed = Own::css_changed;
    GtkTextViewClass* text = GTK_TEXT_VIEW_CLASS(klass);
    text->snapshot_layer = Own::snapshot_layer;
    text->move_cursor = Own::move_cursor;
    text->delete_from_cursor = Own::delete_from_cursor;
    text->extend_selection = Own::extend_selection;
    vermilion::ui::add_code_view_bindings(GTK_WIDGET_CLASS(klass));
}

static void vermilion_code_view_init(VermilionCodeView* self) {
    auto* priv =
        static_cast<VermilionCodeViewPrivate*>(vermilion_code_view_get_instance_private(self));
    priv->code = new vermilion::ui::CodeView(GTK_TEXT_VIEW(self));
}

namespace vermilion::ui {

// The room between the text and the edges.
constexpr int kMargin = 2;

CodeView::CodeView(GtkTextView* view)
    : view_(view), numbers_(GTK_WIDGET(view), [this] {
          return gtk_text_buffer_get_line_count(gtk_text_view_get_buffer(view_));
      }) {
    gtk_text_view_set_left_margin(view_, kMargin);
    gtk_text_view_set_right_margin(view_, kMargin);
    buffer_set_ = gtkx::connect<void(GObject*, GParamSpec*)>(
        view_, "notify::buffer", [this](GObject*, GParamSpec*) { take_buffer(); });
    adjustment_set_ = gtkx::connect<void(GObject*, GParamSpec*)>(
        view_, "notify::vadjustment", [this](GObject*, GParamSpec*) { take_adjustment(); });
    add_keys();
    take_text_drop();
    add_colour_drop();
}

CodeView::~CodeView() {
    if (soon_ != 0) {
        g_source_remove(soon_);
    }
}

void CodeView::take_buffer() {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view_); // borrowed
    remember_view_of(buffer, view_);
    arrival_.forget();
    words_.reset();
    text_ = std::make_unique<TextOfBuffer>(buffer);
    words_ = std::make_unique<TextWords>(*text_, pango_word_breaks,
                                         [hidden = HiddenText(buffer), this](int place) mutable {
                                             if (std::exchange(words_asked_, false)) {
                                                 hidden.forget();
                                             }
                                             return hidden.at(place);
                                         });
    inserting_ = gtkx::connect<void(GtkTextBuffer*, GtkTextIter*, gchar*, gint)>(
        buffer, "insert-text", [this](GtkTextBuffer*, GtkTextIter*, gchar* text, gint size) {
            constexpr std::size_t kMostTyped = 32; // more was pasted
            const std::size_t length =
                size < 0 ? strnlen(text, kMostTyped) : static_cast<std::size_t>(size);
            committed_.assign(text, length < kMostTyped ? length : 0);
        });
    changed_ = gtkx::connect<void(GtkTextBuffer*)>(buffer, "changed", [this](GtkTextBuffer*) {
        if (numbers_shown_ && numbers_.outgrown() && numbers_.measure()) {
            text_gutter_measure(gutter_);
        }
    });
    // After GTK's own handler, which finds out whether anything is selected now.
    selected_ = gtkx::connect_after<void(GtkTextBuffer*, GtkTextIter*, GtkTextMark*)>(
        buffer, "mark-set", [this](GtkTextBuffer* text, GtkTextIter*, GtkTextMark* mark) {
            if ((mark == gtk_text_buffer_get_insert(text) ||
                 mark == gtk_text_buffer_get_selection_bound(text)) &&
                (plain_selection_ || gtk_text_buffer_get_has_selection(text) != FALSE)) {
                mind_selection_soon();
            }
        });
    // GTK keeps a scroll to the cursor until it has measured the lines, and may find it only while
    // it draws. It looks when the view gets its place anew, which comes before that.
    cursor_moved_ = gtkx::connect<void(GObject*, GParamSpec*)>(
        buffer, "notify::cursor-position",
        [this](GObject*, GParamSpec*) { gtk_widget_queue_allocate(GTK_WIDGET(view_)); });
    if (numbers_shown_ && numbers_.measure()) {
        text_gutter_measure(gutter_);
    }
    show_soon();
}

void CodeView::set_scheme(std::shared_ptr<const StyleScheme> scheme) {
    if (scheme == nullptr || scheme == scheme_) {
        return;
    }
    set_scheme_class(GTK_WIDGET(view_), scheme_.get(), *scheme);
    scheme_ = std::move(scheme);
    const auto colour = [this](const char* name, auto which) -> std::optional<GdkRGBA> {
        constexpr GdkRGBA kNone{0.0F, 0.0F, 0.0F, -1.0F};
        const GdkRGBA found = scheme_colour(scheme_.get(), name, which, kNone);
        return found.alpha < 0.0F ? std::nullopt : std::optional<GdkRGBA>(found);
    };
    beside_ = {};
    band_ = colour("current-line", &TextStyle::background);
    number_band_ = colour("current-line-number", &TextStyle::background);
    numbers_.set_look(*scheme_);
    gtk_widget_queue_draw(GTK_WIDGET(view_));
}

void CodeView::measure_row() {
    int height = 0;
    text_width(GTK_WIDGET(view_), "0", &height);
    row_height_ = std::max(height, 1);
}

// The width of the tabs and of the numbers comes from the font.
void CodeView::css_changed() {
    set_tabs();
    measure_row();
    if (numbers_shown_ && numbers_.measure()) {
        text_gutter_measure(gutter_);
    }
    gtk_widget_queue_draw(GTK_WIDGET(view_));
}

void CodeView::set_tab_width(int width) {
    constexpr int kWidest = 32;
    width = std::clamp(width, 1, kWidest);
    if (width != tab_width_) {
        tab_width_ = width;
        set_tabs();
    }
}

// GTK's own tabs are eight wide in its default font.
void CodeView::set_tabs() {
    const int width =
        text_width(GTK_WIDGET(view_), std::string(static_cast<std::size_t>(tab_width_), ' '));
    PangoTabArray* tabs = pango_tab_array_new(1, TRUE);
    pango_tab_array_set_tab(tabs, 0, PANGO_TAB_LEFT, width);
    gtk_text_view_set_tabs(view_, tabs);
    pango_tab_array_free(tabs);
}

void CodeView::set_current_line(bool on) {
    if (on != current_line_) {
        current_line_ = on;
        gtk_widget_queue_draw(GTK_WIDGET(view_));
    }
}

void CodeView::set_line_numbers(bool on) {
    if (on == numbers_shown_) {
        return;
    }
    set_columns(on ? std::vector<GutterColumn*>{&numbers_} : std::vector<GutterColumn*>{});
    numbers_shown_ = on;
    if (on) {
        numbers_.measure();
        text_gutter_measure(gutter_);
    }
}

void CodeView::set_columns(std::vector<GutterColumn*> columns) {
    numbers_shown_ = false;
    gutter_ =
        columns.empty()
            ? nullptr
            : text_gutter_new(gutter_text_of(view_, [this]() -> EditedText& { return *text_; }),
                              std::move(columns), [this]() -> const GdkRGBA* {
                                  return current_line_ && number_band_.has_value() ? &*number_band_
                                                                                   : nullptr;
                              });
    gtk_text_view_set_gutter(view_, GTK_TEXT_WINDOW_LEFT, gutter_);
}

int CodeView::column_of(const GtkTextIter& at) const {
    return visual_column(*text_, gtk_text_iter_get_offset(&at), tab_width_);
}

// A line that GTK has not measured yet has no height, so that right after a change of the text all
// of them may be "in view": there are never more than find room there. Folded lines are left out.
std::vector<CodeView::LineRange> CodeView::lines_in_view() const {
    std::vector<LineRange> ranges;
    GdkRectangle visible;
    gtk_text_view_get_visible_rect(view_, &visible);
    GtkTextIter at;
    gtk_text_view_get_line_at_y(view_, &at, visible.y + visible.height, nullptr);
    const int last = gtk_text_iter_get_line(&at) + 1;
    gtk_text_view_get_line_at_y(view_, &at, visible.y, nullptr);
    gtk_text_iter_backward_line(&at);
    // A scheme may make letters smaller than the font: half its height is a line at least.
    for (int room = 2 * visible.height / row_height_ + 3; room > 0; --room) {
        while (is_hidden(at)) {
            if (gtk_text_iter_forward_to_tag_toggle(&at, nullptr) == FALSE) {
                return ranges;
            }
        }
        const int line = gtk_text_iter_get_line(&at);
        if (line > last) {
            break;
        }
        if (!ranges.empty() && ranges.back().last == line - 1) {
            ranges.back().last = line;
        } else {
            ranges.push_back({line, line});
        }
        if (gtk_text_iter_forward_line(&at) == FALSE) {
            break;
        }
    }
    return ranges;
}

// Whether something else stands beside the gutter than when it was drawn last. A blinking cursor
// has the view drawn many times in a second. Where none is shown, in Compare, the columns have more
// to say than numbers, and are drawn each time.
bool CodeView::gutter_is_old(const std::vector<LineRange>& in_view) {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view_); // borrowed
    GdkRectangle visible;
    gtk_text_view_get_visible_rect(view_, &visible);
    GtkTextIter cursor;
    gtk_text_buffer_get_iter_at_mark(buffer, &cursor, gtk_text_buffer_get_insert(buffer));
    std::vector<int> beside{visible.y,
                            visible.height,
                            gtk_text_iter_get_line(&cursor),
                            gtk_text_buffer_get_has_selection(buffer),
                            gtk_text_buffer_get_line_count(buffer),
                            band_wanted() ? 1 : 0};
    for (const LineRange& lines : in_view) {
        for (int line = lines.first; line <= lines.last; ++line) {
            GtkTextIter at;
            gtk_text_buffer_get_iter_at_line(buffer, &at, line);
            int y = 0;
            int height = 0;
            gtk_text_view_get_line_yrange(view_, &at, &y, &height);
            beside.insert(beside.end(), {line, y, height});
        }
    }
    const bool same = beside == beside_ && gtk_text_view_get_cursor_visible(view_) != FALSE;
    beside_ = std::move(beside);
    return !same;
}

void CodeView::show_colours() {
    TextColours& colours = TextColours::of(gtk_text_view_get_buffer(view_));
    if (!colours.reads()) {
        return;
    }
    for (const LineRange& lines : lines_in_view()) {
        if (!colours.show(lines.first, lines.last)) {
            break; // the rest comes with them
        }
    }
}

// GTK draws the line that a selection starts or ends in once more for every part of it that looks
// different, all of it each time: 85,000 characters of JavaScript in one line are some 20,000
// parts, and their drawing filled the memory until the program ended. It draws the text of a
// selection only when that has a colour. So where such a line has many parts, the selection is a
// veil over the text, which keeps its colours (vm-many-parts in the stylesheets).
void CodeView::mind_selection() {
    constexpr int kMostParts = 200;
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view_); // borrowed
    GtkTextIter start;
    GtkTextIter end;
    const auto many = [](GtkTextIter at) {
        gtk_text_iter_set_line_offset(&at, 0);
        const int line = gtk_text_iter_get_line(&at);
        int parts = 0;
        while (parts <= kMostParts && gtk_text_iter_forward_to_tag_toggle(&at, nullptr) != FALSE &&
               gtk_text_iter_get_line(&at) == line) {
            ++parts;
        }
        return parts > kMostParts;
    };
    const bool plain = gtk_text_buffer_get_selection_bounds(buffer, &start, &end) != FALSE &&
                       (many(start) || many(end));
    if (plain == plain_selection_) {
        return;
    }
    plain_selection_ = plain;
    if (plain) {
        gtk_widget_add_css_class(GTK_WIDGET(view_), "vm-many-parts");
    } else {
        gtk_widget_remove_css_class(GTK_WIDGET(view_), "vm-many-parts");
    }
    // GTK keeps the picture of each line, also when only the look of its selection has changed.
    // This is what it does itself when a window gets or loses the focus: every selected line anew.
    GTK_WIDGET_GET_CLASS(view_)->state_flags_changed(GTK_WIDGET(view_),
                                                     gtk_widget_get_state_flags(GTK_WIDGET(view_)));
}

// In the frame that shows it: GTK takes a key and draws what it did in one turn of the main loop,
// in which only the update of the frame comes between the two.
void CodeView::mind_selection_soon() {
    if (selection_tick_ == 0) {
        selection_tick_ = gtk_widget_add_tick_callback(
            GTK_WIDGET(view_),
            [](GtkWidget*, GdkFrameClock*, gpointer data) -> gboolean {
                auto* code = static_cast<CodeView*>(data);
                code->selection_tick_ = 0;
                code->mind_selection();
                return G_SOURCE_REMOVE;
            },
            this, nullptr); // the widget takes it away when it goes
    }
}

bool CodeView::band_wanted() const {
    GtkRoot* root = gtk_widget_get_root(GTK_WIDGET(view_)); // borrowed
    return current_line_ && band_.has_value() &&
           gtk_widget_is_sensitive(GTK_WIDGET(view_)) != FALSE && root != nullptr &&
           GTK_IS_WINDOW(root) && gtk_window_is_active(GTK_WINDOW(root)) != FALSE &&
           gtk_text_buffer_get_has_selection(gtk_text_view_get_buffer(view_)) == FALSE;
}

void CodeView::draw_band(GtkSnapshot* snapshot) {
    if (!band_wanted()) {
        return;
    }
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view_); // borrowed
    GtkTextIter cursor;
    gtk_text_buffer_get_iter_at_mark(buffer, &cursor, gtk_text_buffer_get_insert(buffer));
    int top = 0;
    int height = 0;
    gtk_text_view_get_line_yrange(view_, &cursor, &top, &height);
    GdkRectangle visible;
    gtk_text_view_get_visible_rect(view_, &visible);
    if (top + height <= visible.y || top >= visible.y + visible.height) {
        return;
    }
    const graphene_rect_t area =
        GRAPHENE_RECT_INIT(static_cast<float>(visible.x), static_cast<float>(top),
                           static_cast<float>(visible.width), static_cast<float>(height));
    gtk_snapshot_append_color(snapshot, &*band_, &area);
}

} // namespace vermilion::ui
