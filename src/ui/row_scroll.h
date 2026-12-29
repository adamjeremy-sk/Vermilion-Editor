// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Which row is at the top of a view, and what its scroll bars are told of it.

#pragma once

#include <gtk/gtk.h>

#include <cstdint>
#include <memory>

#include "gtkx/object_ptr.h"
#include "text/own_text.h"
#include "text/text_layout.h"

namespace vermilion::ui {

// There is always a whole row at the top (Adam, 27 December 2026); the small steps of a touchpad
// add up. The row stays there when lines above it change, or turn out to have more rows than was
// guessed. A change here asks for an allocation of the view, whose size_allocate calls allocate().
class RowScroll {
public:
    static constexpr double kEdge = 2; // pixels left and right of the text

    // `view` is borrowed: this object goes with it. The adjustments can come before the text.
    explicit RowScroll(GtkWidget* view) : view_(view) {}
    ~RowScroll();

    RowScroll(const RowScroll&) = delete;
    RowScroll& operator=(const RowScroll&) = delete;

    void set_text(OwnText& text, TextLayout& layout); // borrowed as well
    void set_row_height(double height) { height_ = height; }
    // The width of what stands at the left of the text, in the view: the gutter.
    void set_beside(int width) { beside_ = width; }
    int beside() const { return beside_; }
    // The room for a row of text.
    double room() const;

    // The two views of a comparison: each can be scrolled to the right as far as the wider one, so
    // that the same place is above the other in both. Until one of them goes.
    static void join_across(RowScroll& one, RowScroll& other);

    void set_adjustment(GtkOrientation orientation, GtkAdjustment* adjustment);
    GtkAdjustment* adjustment(GtkOrientation orientation) const;
    void drop_adjustments();

    // Lines have other rows than before (another width or font): what stands at the top stays.
    void rows_changed();
    // Measures what comes into view, and tells the scroll bars.
    void allocate();

    TextLayout::Row top();
    int whole_rows() const; // in view; at least one
    // Where the left edge of the text is in the view.
    double left() const;

    void put_at_top(TextLayout::Row row);
    // Only as far as it takes to have the place in view, with so many rows beyond it.
    void bring_into_view(int place, int margin = 0);
    // Sideways, so that all between two places of one line is in view, with some room beside it;
    // its start when it is too wide.
    void bring_across(int from, int to);
    // Room below the last row, so that this one can stand in the middle too.
    void set_space_below(bool on);
    // The cursor's row in the middle of the view, as far as the text's start allows it; it stays
    // there when the view or its rows change, until somebody scrolls or another place is brought
    // to the top.
    void centre_cursor();
    bool centred() const { return centred_; }
    void end_centred() { centred_ = false; }
    // So many pixels to the right, or to the left when below 0, as far as there is text.
    void scroll_across(double distance);

private:
    struct Bar {
        gtkx::ObjectPtr<GtkAdjustment> adjustment;
        gulong changed = 0;
    };
    static void down_changed(GtkAdjustment* down, gpointer scroll);
    static void across_changed(GtkAdjustment* across, gpointer scroll);
    static void drop(Bar& bar);

    double page() const;
    std::int64_t rows_above(TextLayout::Row row);
    double value();
    void follow(int at, int removed, int added);
    void find_top();
    int least_rows() const; // of the text in view, at its end
    void put_centre();
    void keep_place();
    void walk(double distance);
    void settle();
    void tell();
    double reach() const;
    void tell_across();

    GtkWidget* view_;
    RowScroll* beside_it_ = nullptr; // join_across()
    OwnText* text_ = nullptr;
    TextLayout* layout_ = nullptr;
    double height_ = 1; // of a row
    int beside_ = 0;
    TextLayout::Row top_;
    double rest_ = 0; // what was scrolled beyond it: less than a row, and not drawn
    int place_ = 0;   // where that row begins in the text; it moves with the edits
    bool space_below_ = false;
    bool centred_ = false;
    bool find_again_ = false; // the row at the top, by that place
    Bar down_;
    Bar across_;
    bool telling_ = false; // it is we who set them
    std::unique_ptr<EditedText::Listener> changing_;
};

} // namespace vermilion::ui
