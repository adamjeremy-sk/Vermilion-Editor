// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Columns of numbers beside the text: those of its lines, and any others.

#pragma once

#include <gtk/gtk.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "core/style_scheme.h"
#include "gtkx/object_ptr.h"
#include "ui/text_gutter.h"

namespace vermilion::ui {

// The width of `text` in the font of `view`, in pixels, and its height when that is asked for.
int text_width(GtkWidget* view, const std::string& text, int* height = nullptr);

// Draws a number at the right end of the column beside each line that has one, in the gutter's
// colour.
class NumberColumn : public GutterColumn {
public:
    // `view` is borrowed and outlives this object; `pad` is the room at both sides of a number.
    NumberColumn(GtkWidget* view, int pad) : view_(view), pad_(pad) {}

    // How the number of the cursor's line looks in `scheme`: in a colour of its own, when the
    // scheme has one, and bold while nothing is selected.
    void set_look(const StyleScheme& scheme);

    int width() const override { return width_; }
    void begin(GtkWidget* gutter, bool selected) override;
    void draw(GtkSnapshot* snapshot, const GutterLine& line) override;

protected:
    // The number beside a line (from 0); 0 for none.
    virtual std::uint32_t number_of(int line) const = 0;

    // Makes room for `number`, the widest there is. True when the width is another one now.
    bool make_room(const std::string& number);

private:
    GtkWidget* view_;
    int pad_;
    int width_ = 0;
    std::optional<GdkRGBA> cursor_colour_;
    bool cursor_bold_ = true;
    // A number as it is drawn. The cursor's blinking draws the view many times in a second, and to
    // lay the numbers out each time took a quarter of that: they are kept as long as the font
    // stays.
    struct Drawn {
        gtkx::ObjectPtr<PangoLayout> layout;
        int width = 0;
        int height = 0;
    };
    static constexpr std::size_t kMostKept = 1000;
    const Drawn& drawn(std::uint32_t number, bool bold);
    std::map<std::pair<std::uint32_t, bool>, Drawn> kept_;
    guint font_serial_ = 0;
    // For the drawing at hand.
    GtkWidget* gutter_ = nullptr;
    GdkRGBA colour_{};
    bool selected_ = false;
};

// The numbers of the text's lines. A click puts the cursor at the start of the line; with Ctrl, or
// a double click, selects the line; with Shift lets the selection reach to it.
class LineNumbers : public NumberColumn {
public:
    // `lines` tells how many lines the text has.
    LineNumbers(GtkWidget* view, std::function<int()> lines);

    // Measures again: for another font, or when the text got more digits. True when the width is
    // another one now.
    bool measure();
    // Whether the last line's number has more or fewer digits than measure() made room for.
    bool outgrown() const;

    bool takes_click(int /*line*/) const override { return true; }
    void clicked(EditedText& text, int line, int presses, GdkModifierType keys) override;

protected:
    std::uint32_t number_of(int line) const override {
        return static_cast<std::uint32_t>(line) + 1;
    }

private:
    std::string widest() const;

    std::function<int()> lines_;
    std::size_t digits_ = 0;
};

} // namespace vermilion::ui
