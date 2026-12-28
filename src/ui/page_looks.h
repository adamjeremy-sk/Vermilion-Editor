// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// All that lies over and under the letters of a document's text.

#pragma once

#include <gtk/gtk.h>

#include <memory>
#include <optional>
#include <vector>

#include "core/editor_settings.h"
#include "core/style_scheme.h"
#include "core/text_matches.h"
#include "flow/bracket_pair.h"
#include "flow/glib_timer.h"
#include "text/own_text.h"
#include "text/text_ranges.h"
#include "ui/own_colours.h"
#include "ui/own_view.h"

namespace vermilion::ui {

inline constexpr const char* kMisspeltLight = "#D0021B";
inline constexpr const char* kMisspeltDark = "#FF6464";

// The colours of the code, the band of the current line, the pair of the bracket at the cursor, the
// matches of a search, bytes that are no text, and the dots under misspelt words: in the colours of
// one scheme. The text itself knows nothing of them, and only what is in view costs anything. Main
// loop only.
class PageLooks {
public:
    // Both are borrowed: this object goes before the view. It gives the view its looks.
    PageLooks(GtkWidget* view, OwnText& text);
    ~PageLooks();

    PageLooks(const PageLooks&) = delete;
    PageLooks& operator=(const PageLooks&) = delete;

    // The colours of the whole view, too: its ground and text, the cursor and what is selected.
    void set_scheme(std::shared_ptr<const StyleScheme> scheme);
    const StyleScheme* scheme() const { return scheme_.get(); }
    OwnColours& colours() { return colours_; }

    // A band behind the cursor's line, while the window has the keyboard and nothing is selected;
    // off at first.
    void set_current_line(bool on);
    // For the gutter: the colour of the cursor's line there; null for none.
    const GdkRGBA* number_band() const;

    // Shades the pair at the cursor soon after the cursor or the text has come to rest; off at
    // first.
    void set_brackets(bool on);
    bool brackets() const { return brackets_on_; }
    std::optional<BracketPair> pair_at(int place);
    // The places that are shaded now: they go with the text through edits.
    const std::vector<int>& shaded() const { return shaded_; }

    // Puts a band behind the block of code around the cursor, a paler one than the cursor's line
    // has, and dims the letters outside the block of code around the cursor (flow/block_lines.h),
    // soon after the cursor or the text has come to rest; off at first. Not of a line where
    // something is selected or found, and nothing where there is no block. The tab width is a
    // block's, too.
    void set_lens(bool on, int tab_width, LensBand band = LensBand::Soft);
    bool dimmed(int line) const;
    // How much of its colour a dimmed letter keeps: it can still be read.
    static constexpr double kDimmed = 0.55;

    // How long the cursor has to rest, in milliseconds.
    static constexpr unsigned kRestMs = 50;

    // Borrowed, and drawn as they are at each drawing until others are set; null for none. Call it
    // after every change of them, too.
    void show_matches(const std::vector<TextMatch>* matches);
    void show_misspelt(const TextRanges* misspelt);
    void set_misspelt_colour(const GdkRGBA& colour);
    const GdkRGBA& misspelt_colour() const { return misspelt_colour_; }

    // Characters that stand for bytes which are no text (core/invalid_text.h), in order. They stay
    // marked through every edit; none takes them away.
    void set_wrong(const std::vector<PlaceRange>& wrong);
    bool has_wrong() const { return wrong_ != nullptr && !wrong_->empty(); }

private:
    PangoAttrList* letters(int line);
    void marks(int line, int from, int to, std::vector<OwnViewMark>& marks);
    const GdkRGBA* ground(int line);
    void dots(int line, int from, int to, std::vector<OwnViewMark>& marks);
    void rest();
    void shade();
    void look_through_lens();
    void mix_lens_band();
    bool in_block(int line) const;
    void lens_changes(int at, int removed, int added);
    void look_again(const std::vector<int>& places);
    bool band_wanted() const;

    GtkWidget* view_;
    OwnText& text_;
    OwnColours colours_;
    std::shared_ptr<const StyleScheme> scheme_;
    bool current_line_ = false;
    std::optional<GdkRGBA> band_;
    std::optional<GdkRGBA> number_band_;
    GdkRGBA match_{};
    GdkRGBA misspelt_colour_{};
    struct Pair {
        std::optional<GdkRGBA> letters;
        std::optional<GdkRGBA> ground;
    } bracket_, wrong_look_;
    bool brackets_on_ = false;
    std::vector<int> shaded_;
    bool lens_on_ = false;
    int tab_width_ = 4;
    LensBand lens_band_ = LensBand::Soft;
    std::optional<GdkRGBA> lens_ground_;
    // What is not dimmed, from a place up to another: the block, and the lines that are selected.
    // They go with the text through edits. No block: nothing is dimmed.
    std::optional<PlaceRange> block_;
    std::optional<PlaceRange> selected_;
    GlibTimer timer_;
    const std::vector<TextMatch>* matches_ = nullptr;
    const TextRanges* misspelt_ = nullptr;
    std::unique_ptr<TextRanges> wrong_;
    std::unique_ptr<EditedText::Listener> changing_;
    std::unique_ptr<EditedText::Listener> changed_;
    std::unique_ptr<EditedText::Listener> moved_;
};

} // namespace vermilion::ui
