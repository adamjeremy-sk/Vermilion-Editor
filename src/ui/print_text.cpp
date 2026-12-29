// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A state of the document for the printer, and the attributes of its lines.

#include "ui/print_text.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>

#include "ui/editor_scheme.h"

namespace vermilion::ui {

PrintText::PrintText(const OwnText& document, const LanguageInfo* language) {
    copy_.load_state(document.state());
    colours_ = std::make_unique<OwnColours>(copy_, [](int, int) {});
    colours_->wait_for_looks();
    colours_->set_scheme(editor_scheme(false));
    colours_->set_language(language);
    selection_begin_ = document.selection().start();
    selection_end_ = document.selection().end();
}

PrintPart PrintText::all() const {
    return part(0, copy_.characters());
}

PrintPart PrintText::part(int begin, int end) const {
    PrintPart part;
    part.begin = begin;
    part.end = end;
    part.first_line = copy_.line_of(begin);
    part.last_line = copy_.line_of(end);
    if (part.last_line > part.first_line && copy_.starts_line(end)) {
        --part.last_line;
    }
    return part;
}

// The places of a line of the part, without its end.
PlaceRange PrintText::bounds(const PrintPart& part, std::size_t index) const {
    const int line = part.first_line + static_cast<int>(index);
    const bool last = line == copy_.line_of(copy_.characters());
    const int end = last ? copy_.characters() : copy_.line_start(line + 1) - 1;
    const int from = std::max(copy_.line_start(line), part.begin);
    return {from, std::max(from, std::min(end, part.end))};
}

std::string PrintText::line(const PrintPart& part, std::size_t index) const {
    const PlaceRange range = bounds(part, index);
    return copy_.piece(range.from, range.to);
}

std::size_t PrintText::colour_lines(const PrintPart& part, std::size_t index, std::size_t count,
                                    std::int64_t limit_us) {
    const std::size_t last = std::min(index + count, part.lines());
    const std::int64_t end = g_get_monotonic_time() + limit_us;
    std::size_t known = index;
    while (known < last) {
        const std::int64_t left = end - g_get_monotonic_time();
        if (left <= 0 || !colours_->know(part.first_line + static_cast<int>(known), left)) {
            break;
        }
        ++known;
    }
    return known - index;
}

AttrListPtr PrintText::attributes(const PrintPart& part, std::size_t index, std::size_t begin,
                                  std::size_t end) {
    AttrListPtr list(pango_attr_list_new(), &pango_attr_list_unref);
    const int line = part.first_line + static_cast<int>(index);
    PangoAttrList* all = colours_->letters(line);
    if (all == nullptr) {
        return list;
    }
    const std::size_t base =
        copy_.piece(copy_.line_start(line), bounds(part, index).from).size() + begin;
    const std::size_t behind = base + (end - begin);
    GSList* each = pango_attr_list_get_attributes(all); // copies
    for (GSList* node = each; node != nullptr; node = node->next) {
        auto* one = static_cast<PangoAttribute*>(node->data);
        const std::size_t from = std::max<std::size_t>(one->start_index, base);
        const std::size_t to = std::min<std::size_t>(one->end_index, behind);
        if (from >= to || one->klass->type == PANGO_ATTR_SCALE) { // paper has one size
            pango_attribute_destroy(one);
            continue;
        }
        one->start_index = static_cast<guint>(from - base);
        one->end_index = static_cast<guint>(to - base);
        pango_attr_list_insert(list.get(), one); // takes it over
    }
    g_slist_free(each);
    pango_attr_list_unref(all);
    return list;
}

} // namespace vermilion::ui
