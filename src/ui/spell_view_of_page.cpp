// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// SpellView over a view of our own text and its looks.

#include "ui/spell_view_of_page.h"

#include <utility>

#include "flow/checked_regions.h"
#include "ui/row_scroll.h"

namespace vermilion::ui {

namespace {

class SpellViewOfPage : public SpellView {
public:
    SpellViewOfPage(GtkWidget* view, OwnText& text, PageLooks& looks)
        : view_(view), text_(text), looks_(looks) {}

    PlaceRange in_view() const override {
        RowScroll& scroll = own_view_scroll(view_);
        const TextLayout::Row top = scroll.top();
        const TextLayout::Row bottom = own_view_layout(view_).moved(top, scroll.whole_rows());
        return {text_.line_start(top.line), text_.line_start(bottom.line + 1)};
    }

    bool read_to(int place, std::int64_t limit_us) override {
        return looks_.colours().know(text_.line_of(place), limit_us);
    }

    std::vector<CharRange> checked_regions(int from, int to) override {
        return vermilion::checked_regions(
            text_, from, to, [this](int line) -> const std::vector<LineLooks::Classes>& {
                return looks_.colours().classes_of(line);
            });
    }

    SpellRules rules() const override { return spell_rules_of(looks_.colours().language()); }

    void underline(const TextRanges* misspelt) override { looks_.show_misspelt(misspelt); }
    void draw() override { gtk_widget_queue_draw(view_); }

    void listen(std::function<void()> language, std::function<void(int, int)> reread) override {
        looks_.colours().listen(std::move(language), std::move(reread));
    }

private:
    GtkWidget* view_;
    OwnText& text_;
    PageLooks& looks_;
};

} // namespace

SpellRules spell_rules_of(const LanguageInfo* language) {
    return language != nullptr && (language->section == "Source" || language->section == "Script")
               ? SpellRules::Code
               : SpellRules::Text;
}

std::unique_ptr<SpellAdapter> spelling_of(GtkWidget* view, std::shared_ptr<OwnText> text,
                                          PageLooks& looks, SpellChecker& checker,
                                          std::function<bool()> busy) {
    auto of_page = std::make_unique<SpellViewOfPage>(view, *text, looks);
    return std::make_unique<SpellAdapter>(std::move(text), std::move(of_page), checker,
                                          std::move(busy));
}

} // namespace vermilion::ui
