// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Pango draws the pieces of a row; the drawing is a node that is moved to where the row stands.

#include "ui/row_painter.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "gtkx/object_ptr.h"

namespace vermilion::ui {

void RowPainter::drop(std::vector<Painted>& painted) {
    for (Painted& one : painted) {
        g_clear_pointer(&one.node, gsk_render_node_unref);
    }
    painted.clear();
}

void RowPainter::forget() {
    drop(now_);
    drop(before_);
}

void RowPainter::begin(GtkWidget* view, const GdkRGBA& colour) {
    drop(before_);
    if (gdk_rgba_equal(&colour, &colour_) == FALSE) {
        drop(now_);
    }
    view_ = view;
    colour_ = colour;
    std::swap(now_, before_);
}

void RowPainter::piece(GtkSnapshot* snapshot, std::string_view text, PangoAttrList* looks,
                       bool right_to_left, double x, double baseline) const {
    PangoContext* context = gtk_widget_get_pango_context(view_);
    const PangoDirection before = pango_context_get_base_dir(context);
    pango_context_set_base_dir(context, right_to_left ? PANGO_DIRECTION_RTL : PANGO_DIRECTION_LTR);
    const auto layout = gtkx::ObjectPtr<PangoLayout>::adopt(pango_layout_new(context));
    pango_layout_set_auto_dir(layout.get(), FALSE);
    pango_layout_set_single_paragraph_mode(layout.get(), TRUE);
    pango_layout_set_text(layout.get(), text.data(), static_cast<int>(text.size()));
    pango_layout_set_attributes(layout.get(), looks);
    const double own = pango_layout_get_baseline(layout.get()) / static_cast<double>(PANGO_SCALE);
    const graphene_point_t place =
        GRAPHENE_POINT_INIT(static_cast<float>(x), static_cast<float>(std::round(baseline - own)));
    gtk_snapshot_save(snapshot);
    gtk_snapshot_translate(snapshot, &place);
    gtk_snapshot_append_layout(snapshot, layout.get(), &colour_);
    gtk_snapshot_restore(snapshot);
    pango_context_set_base_dir(context, before);
}

void RowPainter::row(GtkSnapshot* snapshot, const TextState& text, int start,
                     std::shared_ptr<const LineLayout> line, int row, double left, double top,
                     double baseline, double width, const std::function<PangoAttrList*()>& looks) {
    Painted now{std::move(line), row, left, width, nullptr};
    const auto is_it = [&now](const Painted& one) {
        return one.line == now.line && one.row == now.row && one.left == now.left &&
               one.width == now.width;
    };
    const auto same = std::find_if(before_.begin(), before_.end(), is_it);
    // One that has parts in several places is asked for once for each: it is painted already.
    const auto again = std::find_if(now_.begin(), now_.end(), is_it);
    if (again != now_.end()) {
        now.node = again->node != nullptr ? gsk_render_node_ref(again->node) : nullptr;
    } else if (same != before_.end()) {
        now.node = std::exchange(same->node, nullptr);
    } else {
        GtkSnapshot* own = gtk_snapshot_new();
        PangoAttrList* whole = looks();
        // The bytes of the line before a piece, which are counted from the one before it.
        int place = 0;
        std::size_t byte = 0;
        for (const LineLayout::Piece& part : now.line->pieces(row, -left, width - left)) {
            PangoAttrList* cut = nullptr;
            if (whole != nullptr) { // its places are counted from the start of the line
                const std::string between = text.piece(start + std::min(place, part.from),
                                                       start + std::max(place, part.from));
                byte = part.from >= place ? byte + between.size() : byte - between.size();
                place = part.from;
                cut = pango_attr_list_copy(whole);
                pango_attr_list_update(cut, 0, static_cast<int>(byte), 0);
            }
            piece(own, text.piece(start + part.from, start + part.to), cut, part.right_to_left,
                  left + part.x, baseline);
            g_clear_pointer(&cut, pango_attr_list_unref);
        }
        g_clear_pointer(&whole, pango_attr_list_unref);
        now.node = gtk_snapshot_free_to_node(own);
    }
    if (now.node != nullptr) {
        const graphene_point_t place = GRAPHENE_POINT_INIT(0, static_cast<float>(top));
        gtk_snapshot_save(snapshot);
        gtk_snapshot_translate(snapshot, &place);
        gtk_snapshot_append_node(snapshot, now.node);
        gtk_snapshot_restore(snapshot);
    }
    now_.push_back(std::move(now));
}

} // namespace vermilion::ui
