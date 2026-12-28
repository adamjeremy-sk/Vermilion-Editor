// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Puts the looks of a line together when the view asks for them.

#include "ui/page_looks.h"

#include <algorithm>
#include <string>
#include <utility>

#include "flow/block_lines.h"
#include "ui/editor_scheme.h"
#include "ui/view_cursor.h"

namespace vermilion::ui {

namespace {

// In a very long row each piece takes its time to paint.
constexpr std::size_t kMostInRow = 2000;

std::optional<GdkRGBA> colour(const StyleScheme* scheme, const char* name,
                              std::optional<std::string> TextStyle::*which) {
    constexpr GdkRGBA kNone{0, 0, 0, -1};
    const GdkRGBA found = scheme_colour(scheme, name, which, kNone);
    return found.alpha < 0 ? std::nullopt : std::optional<GdkRGBA>(found);
}

} // namespace

PageLooks::PageLooks(GtkWidget* view, OwnText& text)
    : view_(view), text_(text),
      colours_(text, [view](int first, int last) { own_view_look_again(view, first, last); }) {
    gdk_rgba_parse(&misspelt_colour_, kMisspeltLight);
    changing_ = text.listen([this](int at, int removed, int added) {
        if (wrong_ != nullptr) {
            wrong_->changing(at, removed, added);
        }
        std::vector<int> still; // the line of one that goes is drawn anew by the edit
        for (const int place : shaded_) {
            if (place < at) {
                still.push_back(place);
            } else if (place >= at + removed) {
                still.push_back(place + added - removed);
            }
        }
        shaded_ = std::move(still);
        lens_changes(at, removed, added);
    });
    changed_ = text.listen_after([this] { rest(); });
    moved_ = text.listen_selection([this] { rest(); });
    OwnViewLooks looks;
    looks.prepare = [this](int first, int last) { colours_.prepare(first, last); };
    looks.letters = [this](int line) { return letters(line); };
    looks.marks = [this](int line, int from, int to, std::vector<OwnViewMark>& all) {
        marks(line, from, to, all);
    };
    looks.ground = [this](int line) { return ground(line); };
    looks.dots = [this](int line, int from, int to, std::vector<OwnViewMark>& all) {
        dots(line, from, to, all);
    };
    own_view_set_looks(view, std::move(looks));
}

PageLooks::~PageLooks() {
    own_view_set_looks(view_, {}); // the view can live on for a moment
}

void PageLooks::set_scheme(std::shared_ptr<const StyleScheme> scheme) {
    if (scheme == nullptr || scheme == scheme_) {
        return;
    }
    set_scheme_class(view_, scheme_.get(), *scheme);
    scheme_ = std::move(scheme);
    const StyleScheme* of = scheme_.get();
    band_ = colour(of, "current-line", &TextStyle::background);
    number_band_ = colour(of, "current-line-number", &TextStyle::background);
    constexpr GdkRGBA kYellow{1.0F, 1.0F, 0.47F, 1.0F};
    match_ = colour(of, "search-match", &TextStyle::background).value_or(kYellow);
    bracket_ = {colour(of, "bracket-match", &TextStyle::foreground),
                colour(of, "bracket-match", &TextStyle::background)};
    wrong_look_ = {colour(of, "def:error", &TextStyle::foreground),
                   colour(of, "def:error", &TextStyle::background)};
    own_view_cursor(view_).set_colour(colour(of, "cursor", &TextStyle::foreground));
    mix_lens_band();
    colours_.set_scheme(scheme_);
}

void PageLooks::set_current_line(bool on) {
    if (on != current_line_) {
        current_line_ = on;
        gtk_widget_queue_draw(view_);
        own_view_look_again(view_, 0, 0); // the gutter, too
    }
}

const GdkRGBA* PageLooks::number_band() const {
    return current_line_ && number_band_.has_value() ? &*number_band_ : nullptr;
}

bool PageLooks::band_wanted() const {
    GtkRoot* root = gtk_widget_get_root(view_); // borrowed
    return current_line_ && band_.has_value() && gtk_widget_is_sensitive(view_) != FALSE &&
           root != nullptr && GTK_IS_WINDOW(root) &&
           gtk_window_is_active(GTK_WINDOW(root)) != FALSE && text_.selection().empty();
}

const GdkRGBA* PageLooks::ground(int line) {
    if (const GdkRGBA* own = colours_.ground(line)) {
        return own;
    }
    if (band_wanted() && text_.line_of(text_.selection().cursor) == line) {
        return &*band_;
    }
    return lens_ground_.has_value() && in_block(line) ? &*lens_ground_ : nullptr;
}

// Between the ground of the text and the band of the cursor's line, which stays the stronger one.
void PageLooks::mix_lens_band() {
    const auto under = colour(scheme_.get(), "text", &TextStyle::background);
    lens_ground_.reset();
    if (under.has_value() && band_.has_value()) {
        const float share = lens_band_ == LensBand::Strong   ? 0.75F
                            : lens_band_ == LensBand::Medium ? 0.55F
                                                             : 0.35F;
        const auto mixed = [share](float from, float to) { return from + (to - from) * share; };
        lens_ground_ = GdkRGBA{mixed(under->red, band_->red), mixed(under->green, band_->green),
                               mixed(under->blue, band_->blue), 1.0F};
    }
}

bool PageLooks::in_block(int line) const {
    const int start = text_.line_start(line);
    return block_.has_value() && block_->from <= start &&
           start < std::max(block_->to, block_->from + 1);
}

// The letters of the shaded pair, and of what is no text, have colours of their own.
PangoAttrList* PageLooks::letters(int line) {
    PangoAttrList* list = colours_.letters(line);
    const int start = text_.line_start(line);
    const int end = text_.line_start(line + 1);
    const auto add = [&](int from, int to, const std::optional<GdkRGBA>& with) {
        if (!with.has_value() || from >= to) {
            return;
        }
        PangoAttrList* own = list != nullptr ? pango_attr_list_copy(list) : pango_attr_list_new();
        g_clear_pointer(&list, pango_attr_list_unref); // it may be shared with others
        list = own;
        const auto part = [](float share) { return static_cast<guint16>(share * 65535 + 0.5F); };
        PangoAttribute* one =
            pango_attr_foreground_new(part(with->red), part(with->green), part(with->blue));
        one->start_index = static_cast<guint>(text_.piece(start, from).size());
        one->end_index = one->start_index + static_cast<guint>(text_.piece(from, to).size());
        pango_attr_list_change(list, one);
    };
    if (wrong_ != nullptr) {
        std::size_t count = 0;
        for (auto range = wrong_->ending_after(start);
             range.has_value() && range->from < end && ++count < kMostInRow;
             range = wrong_->ending_after(range->to)) {
            add(std::max(start, range->from), std::min(end, range->to), wrong_look_.letters);
        }
    }
    for (const int place : shaded_) {
        if (start <= place && place < end) {
            add(place, place + 1, bracket_.letters);
        }
    }
    if (dimmed(line)) {
        PangoAttrList* own = list != nullptr ? pango_attr_list_copy(list) : pango_attr_list_new();
        g_clear_pointer(&list, pango_attr_list_unref);
        list = own;
        pango_attr_list_change(
            list, pango_attr_foreground_alpha_new(static_cast<guint16>(kDimmed * 65535)));
    }
    return list;
}

void PageLooks::marks(int line, int from, int to, std::vector<OwnViewMark>& marks) {
    colours_.marks(line, marks);
    const int start = text_.line_start(line);
    const auto add = [&](int first, int last, const GdkRGBA& with) {
        marks.push_back({std::max(first - start, from), std::min(last - start, to), with});
    };
    if (wrong_ != nullptr && wrong_look_.ground.has_value()) {
        for (auto range = wrong_->ending_after(start + from);
             range.has_value() && range->from < start + to;
             range = wrong_->ending_after(range->to)) {
            add(range->from, range->to, *wrong_look_.ground);
        }
    }
    if (matches_ != nullptr) {
        auto match = std::upper_bound(matches_->begin(), matches_->end(), start + from,
                                      [](int at, const TextMatch& one) { return at < one.end; });
        for (std::size_t count = 0;
             match != matches_->end() && match->start < start + to && count < kMostInRow; ++count) {
            const int first = match->start; // those that touch are one piece
            int last = match->end;
            for (++match; match != matches_->end() && match->start == last; ++match) {
                last = match->end;
            }
            add(first, last, match_);
        }
    }
    for (const int place : shaded_) {
        if (bracket_.ground.has_value() && start + from <= place && place < start + to) {
            add(place, place + 1, *bracket_.ground);
        }
    }
}

void PageLooks::dots(int line, int from, int to, std::vector<OwnViewMark>& marks) {
    if (misspelt_ == nullptr) {
        return;
    }
    const int start = text_.line_start(line);
    for (auto range = misspelt_->ending_after(start + from);
         range.has_value() && range->from < start + to;
         range = misspelt_->ending_after(range->to)) {
        marks.push_back({std::max(range->from - start, from), std::min(range->to - start, to),
                         misspelt_colour_});
    }
}

void PageLooks::set_brackets(bool on) {
    if (on != brackets_on_) {
        brackets_on_ = on;
        timer_.stop();
        shade();
    }
}

void PageLooks::rest() {
    if (brackets_on_ || lens_on_) {
        timer_.start(kRestMs, [this] {
            shade();
            look_through_lens();
        });
    }
}

void PageLooks::set_lens(bool on, int tab_width, LensBand band) {
    if (band != lens_band_) {
        lens_band_ = band;
        mix_lens_band();
        gtk_widget_queue_draw(view_);
    }
    if (on != lens_on_ || (on && tab_width != tab_width_)) {
        lens_on_ = on;
        tab_width_ = tab_width;
        look_through_lens();
    }
}

bool PageLooks::dimmed(int line) const {
    if (!block_.has_value() || in_block(line)) {
        return false;
    }
    const int start = text_.line_start(line);
    const int end = text_.line_start(line + 1);
    if (selected_.has_value() && selected_->from <= start && start < selected_->to) {
        return false;
    }
    if (matches_ != nullptr) {
        const auto match =
            std::upper_bound(matches_->begin(), matches_->end(), start,
                             [](int at, const TextMatch& one) { return at < one.end; });
        return match == matches_->end() || match->start >= end;
    }
    return true;
}

void PageLooks::look_through_lens() {
    std::optional<PlaceRange> block;
    std::optional<PlaceRange> selected;
    const TextSelection now = text_.selection();
    if (lens_on_) {
        const auto lines =
            block_around(text_, text_.line_of(now.cursor), tab_width_, [this](int line) {
                return (colours_.classes_at(text_.line_start(line)) &
                        (kClassComment | kClassString)) != 0;
            });
        if (lines) {
            block = {text_.line_start(lines->first), text_.line_start(lines->last + 1)};
            if (!now.empty()) {
                selected = {text_.line_start(text_.line_of(now.start())), now.end()};
            }
        }
    }
    if (!(block == block_ && selected == selected_)) {
        block_ = block;
        selected_ = selected;
        own_view_look_again(view_, 0, text_.state().lines());
    }
}

// What is typed at the end of the block's last line is in it; a line that is put in behind it or
// before it is not, until the cursor rests.
void PageLooks::lens_changes(int at, int removed, int added) {
    const auto moved = [&](int place) {
        return place <= at ? place : std::max(at, place - removed) + added;
    };
    for (std::optional<PlaceRange>* lit : {&block_, &selected_}) {
        if (lit->has_value()) {
            **lit = {moved((*lit)->from), moved((*lit)->to)};
        }
    }
}

std::optional<BracketPair> PageLooks::pair_at(int place) {
    return bracket_pair(text_, place, [this](int at) {
        const int classes = colours_.classes_at(at);
        return ((classes & kClassComment) != 0 ? 1 : 0) | ((classes & kClassString) != 0 ? 2 : 0);
    });
}

void PageLooks::look_again(const std::vector<int>& places) {
    for (const int place : places) {
        const int line = text_.line_of(place);
        own_view_look_again(view_, line, line + 1);
    }
}

void PageLooks::shade() {
    std::vector<int> now;
    if (const auto pair = brackets_on_ ? pair_at(text_.selection().cursor) : std::nullopt) {
        now = {pair->bracket, pair->other};
    }
    if (now != shaded_) {
        const std::vector<int> before = std::exchange(shaded_, std::move(now));
        look_again(before);
        look_again(shaded_);
    }
}

void PageLooks::show_matches(const std::vector<TextMatch>* matches) {
    matches_ = matches;
    if (block_.has_value()) {
        own_view_look_again(view_, 0, text_.state().lines()); // a line with one is not dimmed
    }
    gtk_widget_queue_draw(view_);
}

void PageLooks::show_misspelt(const TextRanges* misspelt) {
    misspelt_ = misspelt;
    gtk_widget_queue_draw(view_);
}

void PageLooks::set_misspelt_colour(const GdkRGBA& colour) {
    misspelt_colour_ = colour;
    gtk_widget_queue_draw(view_);
}

void PageLooks::set_wrong(const std::vector<PlaceRange>& wrong) {
    if (wrong.empty() && wrong_ == nullptr) {
        return;
    }
    wrong_.reset();
    if (!wrong.empty()) {
        wrong_ = std::make_unique<TextRanges>(text_.characters());
        wrong_->put(0, text_.characters(), wrong);
    }
    own_view_look_again(view_, 0, text_.state().lines());
}

} // namespace vermilion::ui
