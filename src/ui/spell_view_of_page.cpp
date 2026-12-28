// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// SpellView over a GtkTextView and the TextColours of its buffer.

#include "ui/spell_view_of_page.h"

#include <utility>

#include "ui/editor_text_view.h"
#include "ui/spell_regions.h"
#include "ui/text_colours.h"
#include "ui/text_of_buffer.h"

namespace vermilion::ui {

namespace {

class SpellViewOfPage : public SpellView {
public:
    explicit SpellViewOfPage(GtkWidget* view) : view_(view) {}

    PlaceRange in_view() const override {
        GtkTextView* view = GTK_TEXT_VIEW(view_);
        GdkRectangle visible;
        gtk_text_view_get_visible_rect(view, &visible);
        GtkTextIter top;
        GtkTextIter bottom;
        gtk_text_view_get_line_at_y(view, &top, visible.y, nullptr);
        gtk_text_view_get_line_at_y(view, &bottom, visible.y + visible.height, nullptr);
        gtk_text_iter_forward_line(&bottom);
        return {gtk_text_iter_get_offset(&top), gtk_text_iter_get_offset(&bottom)};
    }

    bool read_to(int place, std::int64_t limit_us) override {
        const GtkTextIter at = iter_at(place);
        return TextColours::of(buffer()).read_to(gtk_text_iter_get_line(&at), limit_us);
    }

    std::vector<CharRange> checked_regions(int from, int to) override {
        return ui::checked_regions(buffer(), iter_at(from), iter_at(to));
    }

    SpellRules rules() const override { return spell_rules_of(buffer()); }

    void underline(const TextRanges* misspelt) override {
        editor_text_view_set_underline(view_, misspelt);
    }

    void draw() override { gtk_widget_queue_draw(view_); }

    void listen(std::function<void()> language, std::function<void(int, int)> reread) override {
        TextColours::of(buffer()).listen(std::move(language), std::move(reread));
    }

private:
    GtkTextBuffer* buffer() const { return gtk_text_view_get_buffer(GTK_TEXT_VIEW(view_)); }

    GtkTextIter iter_at(int place) const {
        GtkTextIter at;
        gtk_text_buffer_get_iter_at_offset(buffer(), &at, place);
        return at;
    }

    GtkWidget* view_; // borrowed; the page owns it
};

} // namespace

std::unique_ptr<SpellAdapter> spelling_of(GtkWidget* view, SpellChecker& checker,
                                          std::function<bool()> busy) {
    return std::make_unique<SpellAdapter>(
        std::make_shared<TextOfBuffer>(gtk_text_view_get_buffer(GTK_TEXT_VIEW(view))),
        std::make_unique<SpellViewOfPage>(view), checker, std::move(busy));
}

} // namespace vermilion::ui
