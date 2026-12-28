// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the view of our own text on a real display (they skip without one): what stands at its
// top through scrolling, edits and other widths, and that it draws.

#include "ui/gutter_text.h"
#include "ui/line_numbers.h"
#include "ui/own_view.h"
#include "ui/own_view_input.h"
#include "ui/row_scroll.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

#include "diff_pixels.h"

namespace {

using vermilion::OwnText;
using vermilion::TextLayout;
using vermilion::ui::own_view_gutter;
using vermilion::ui::own_view_key;
using vermilion::ui::own_view_layout;
using vermilion::ui::own_view_look_again;
using vermilion::ui::own_view_new;
using vermilion::ui::own_view_place_at;
using vermilion::ui::own_view_row_height;
using vermilion::ui::own_view_scroll;
using vermilion::ui::own_view_set_columns;
using vermilion::ui::own_view_set_looks;
using vermilion::ui::own_view_set_wrap;
using vermilion::ui::own_view_show_cursor;

bool g_display = false;

std::string many_lines(int count) {
    std::string text;
    for (int i = 0; i < count; ++i) {
        text += std::to_string(i);
        text += i % 3 == 0 ? " is a line that is so long that it has to be wrapped in a window as "
                             "narrow as this one is, more than once\n"
                           : " short\n";
    }
    return text;
}

class Shown {
public:
    explicit Shown(const std::string& start, bool wrap = true) {
        text.load(start);
        window_ = gtk_window_new();
        gtk_window_set_default_size(GTK_WINDOW(window_), 400, 300);
        scrolled_ = gtk_scrolled_window_new();
        view = own_view_new(text);
        own_view_set_wrap(view, wrap);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_), view);
        gtk_window_set_child(GTK_WINDOW(window_), scrolled_);
        gtk_window_present(GTK_WINDOW(window_));
        diff_pixels::wait_drawn(view);
    }
    ~Shown() { gtk_window_destroy(GTK_WINDOW(window_)); }
    Shown(const Shown&) = delete;
    Shown& operator=(const Shown&) = delete;

    GtkAdjustment* down() const {
        return gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scrolled_));
    }
    GtkAdjustment* across() const {
        return gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(scrolled_));
    }
    double end() const {
        return gtk_adjustment_get_upper(down()) - gtk_adjustment_get_page_size(down());
    }
    void scroll_by(double distance) const {
        gtk_adjustment_set_value(down(), gtk_adjustment_get_value(down()) + distance);
        diff_pixels::wait_drawn(view);
    }
    double rows_above_top() const {
        const TextLayout::Row top = own_view_scroll(view).top();
        return static_cast<double>(own_view_layout(view).rows_above(top.line) + top.row);
    }
    // The bar is where the view is: less than a row further, which waits for the next step.
    void expect_together() const {
        const double height = own_view_row_height(view);
        const double page = gtk_adjustment_get_page_size(down());
        const double rest = gtk_adjustment_get_value(down()) - rows_above_top() * height;
        EXPECT_GE(rest, -0.01);
        EXPECT_LT(rest, height);
        // At the end the last row is wholly in view.
        const auto rows = static_cast<double>(own_view_layout(view).rows());
        EXPECT_NEAR(end(), std::max(0.0, rows - std::floor(page / height)) * height, 0.01);
        EXPECT_LE(gtk_adjustment_get_value(down()), end() + 0.01);
    }

    OwnText text;
    GtkWidget* view = nullptr;

private:
    GtkWidget* window_ = nullptr;
    GtkWidget* scrolled_ = nullptr;
};

TEST(OwnViewTest, ItScrollsByWholeRowsAndLosesNoSmallStep) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    const Shown shown(many_lines(3000));
    const double height = own_view_row_height(shown.view);
    // A touchpad's steps of a third of a row add up.
    for (int i = 0; i < 7; ++i) {
        shown.scroll_by(height / 3 + 0.01);
    }
    EXPECT_EQ(shown.rows_above_top(), 2);
    std::mt19937 random(1);
    for (int i = 0; i < 60; ++i) {
        // What is in view moves by just as many rows, whatever was guessed above it.
        const TextLayout::Row before = own_view_scroll(shown.view).top();
        const double rest =
            gtk_adjustment_get_value(shown.down()) - shown.rows_above_top() * height;
        const double distance = static_cast<double>(random() % 400) - 180;
        shown.scroll_by(distance);
        shown.expect_together();
        const TextLayout::Row after = own_view_scroll(shown.view).top();
        if (after.line > 0 || after.row > 0) {
            const auto rows = static_cast<int>(std::floor((rest + distance) / height));
            const TextLayout::Row there = own_view_layout(shown.view).moved(before, rows);
            EXPECT_EQ(after.line, there.line) << "round " << i;
            EXPECT_EQ(after.row, there.row) << "round " << i;
        }
        if (i % 15 == 14) { // a jump
            gtk_adjustment_set_value(shown.down(), shown.end() * (random() % 100) / 100);
            diff_pixels::wait_drawn(shown.view);
            shown.expect_together();
        }
    }
}

TEST(OwnViewTest, TheEndAndTheStartAreReached) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    const Shown shown(many_lines(5000));
    for (int i = 0; i < 3; ++i) { // the end moves while the last lines are measured
        gtk_adjustment_set_value(shown.down(), shown.end());
        diff_pixels::wait_drawn(shown.view);
    }
    shown.expect_together();
    EXPECT_NEAR(gtk_adjustment_get_value(shown.down()), shown.end(), 0.01);
    gtk_adjustment_set_value(shown.down(), 0);
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(own_view_scroll(shown.view).top().line, 0);
    EXPECT_EQ(own_view_scroll(shown.view).top().row, 0);
}

TEST(OwnViewTest, WhatIsAtTheTopStaysThroughEditsAboveIt) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    Shown shown(many_lines(2000));
    shown.scroll_by(6000);
    const auto top_text = [&shown] {
        const TextLayout::Row row = own_view_scroll(shown.view).top();
        const int start = shown.text.line_start(row.line) +
                          own_view_layout(shown.view).line(row.line)->row_start(row.row);
        return shown.text.piece(start, start + 12);
    };
    const std::string before = top_text();
    shown.text.replace(0, 0, "some\nmore\nlines\n");
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(top_text(), before);
    shown.expect_together();
    shown.text.replace(0, shown.text.line_start(50), "");
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(top_text(), before);
    shown.text.undo();
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(top_text(), before);
    own_view_layout(shown.view).hide(3, 20);
    gtk_widget_queue_allocate(shown.view);
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(top_text(), before);
    shown.expect_together();
    // Nearly all of it goes: no empty room is left where text could be.
    shown.text.replace(200, shown.text.characters(), "");
    diff_pixels::wait_drawn(shown.view);
    shown.expect_together();
    EXPECT_EQ(own_view_scroll(shown.view).top().line, 0);
}

TEST(OwnViewTest, WithoutWrappingItScrollsAcrossToTheLongestLine) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    Shown shown("short\n" + std::string(500, 'm') + "\nshort", false);
    const double upper = gtk_adjustment_get_upper(shown.across());
    EXPECT_GE(upper, own_view_layout(shown.view).line(1)->right(0));
    gtk_adjustment_set_value(shown.across(), 700);
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(gtk_adjustment_get_value(shown.across()), 700);
    own_view_set_wrap(shown.view, true);
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(gtk_adjustment_get_value(shown.across()), 0);
    EXPECT_GT(own_view_layout(shown.view).line(1)->rows(), 5);
    shown.expect_together();
}

// The view's controller of a type, to be told what the mouse did.
GtkEventController* controller_of(GtkWidget* view, GType type, guint button = GDK_BUTTON_PRIMARY) {
    GListModel* all = gtk_widget_observe_controllers(view);
    GtkEventController* found = nullptr;
    for (guint i = 0; i < g_list_model_get_n_items(all) && found == nullptr; ++i) {
        auto* one = GTK_EVENT_CONTROLLER(g_list_model_get_item(all, i));
        const bool primary = !GTK_IS_GESTURE_SINGLE(one) ||
                             gtk_gesture_single_get_button(GTK_GESTURE_SINGLE(one)) == button;
        found = G_OBJECT_TYPE(one) == type && primary ? one : nullptr;
        g_object_unref(one); // the view holds it
    }
    g_object_unref(all);
    return found;
}

struct Point {
    double x = 0;
    double y = 0;
};

// The middle of the letter at a place in view.
Point point_of(const Shown& shown, int place) {
    TextLayout& layout = own_view_layout(shown.view);
    const TextLayout::Row row = layout.row_of(place);
    const TextLayout::Row top = own_view_scroll(shown.view).top();
    const double height = own_view_row_height(shown.view);
    const auto down = static_cast<double>(layout.rows_above(row.line) + row.row -
                                          layout.rows_above(top.line) - top.row);
    return {own_view_scroll(shown.view).left() + layout.x_of(place) + 1, (down + 0.5) * height};
}

void press(const Shown& shown, int times, int place) {
    const Point at = point_of(shown, place);
    g_signal_emit_by_name(controller_of(shown.view, GTK_TYPE_GESTURE_CLICK), "pressed", times, at.x,
                          at.y);
}

void drag_to(const Shown& shown, Point to) {
    g_signal_emit_by_name(controller_of(shown.view, GTK_TYPE_GESTURE_DRAG), "drag-update", to.x,
                          to.y);
}

std::string selected(const Shown& shown) {
    const vermilion::TextSelection selection = shown.text.selection();
    return shown.text.piece(selection.start(), selection.end());
}

TEST(OwnViewTest, TheMouseSelectsPlacesWordsAndLines) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    const Shown shown("one two_three four\nfive six\nseven");
    press(shown, 1, 5);
    EXPECT_EQ(shown.text.selection().cursor, 5);
    drag_to(shown, point_of(shown, 14));
    EXPECT_EQ(selected(shown), "wo_three ");
    press(shown, 2, 6);
    EXPECT_EQ(selected(shown), "two_three");
    drag_to(shown, point_of(shown, 25)); // word by word
    EXPECT_EQ(selected(shown), "two_three four\nfive six");
    drag_to(shown, point_of(shown, 1)); // back over the first, which stays selected
    EXPECT_EQ(selected(shown), "one two_three");
    press(shown, 3, 21);
    EXPECT_EQ(selected(shown), "five six\n");
    drag_to(shown, point_of(shown, 30));
    EXPECT_EQ(selected(shown), "five six\nseven");
}

TEST(OwnViewTest, HeldOutsideTheMouseScrolls) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    const Shown shown(many_lines(500));
    press(shown, 1, 3);
    drag_to(shown, {50, 330});
    EXPECT_TRUE(diff_pixels::spin_until([&shown] { return shown.rows_above_top() > 10; }));
    g_signal_emit_by_name(controller_of(shown.view, GTK_TYPE_GESTURE_DRAG), "drag-end", 0.0, 0.0);
    const double there = shown.rows_above_top();
    diff_pixels::spin(200);
    EXPECT_EQ(shown.rows_above_top(), there);
    EXPECT_EQ(shown.text.selection().anchor, 3);
    EXPECT_GT(shown.text.selection().cursor, 300);
}

TEST(OwnViewTest, HeldBesideTheMouseScrollsAcross) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    const Shown shown(std::string(400, 'a') + "\nshort", false);
    press(shown, 1, 10);
    drag_to(shown, {430, 5});
    EXPECT_TRUE(diff_pixels::spin_until([&shown] { return shown.text.selection().cursor == 400; }));
    drag_to(shown, {-30, 5});
    // The mouse is beside the start of the line before all of it is in view: it goes on until then.
    EXPECT_TRUE(diff_pixels::spin_until(
        [&shown] { return gtk_adjustment_get_value(shown.across()) == 0; }));
    EXPECT_EQ(shown.text.selection().cursor, 0);
    g_signal_emit_by_name(controller_of(shown.view, GTK_TYPE_GESTURE_DRAG), "drag-end", 0.0, 0.0);
}

// What a search has found is wholly in view, with some rows around it.
TEST(OwnViewTest, WhatIsFoundIsInViewFromEndToEnd) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    std::string text;
    for (int i = 0; i < 300; ++i) {
        text += std::string(static_cast<std::size_t>(i % 5 * 120), 'x') + " needle " +
                std::string(300, 'y') + "\n";
    }
    Shown shown(text, false);
    std::mt19937 random(5);
    for (int round = 0; round < 60; ++round) {
        const int line = static_cast<int>(random() % 300);
        const int at = shown.text.line_start(line) + line % 5 * 120 + 1;
        const bool back = random() % 2 != 0;
        shown.text.select({back ? at + 6 : at, back ? at : at + 6});
        own_view_show_cursor(shown.view);
        diff_pixels::wait_drawn(shown.view);
        const Point first = point_of(shown, at);
        const Point last = point_of(shown, at + 6);
        ASSERT_GE(first.x, 0) << "round " << round;
        ASSERT_LE(last.x, gtk_widget_get_width(shown.view)) << "round " << round;
        const double height = own_view_row_height(shown.view);
        const double row = first.y / height; // rows above it, and a half
        ASSERT_GE(row, std::min(line, 3)) << "round " << round;
        const int whole = own_view_scroll(shown.view).whole_rows();
        ASSERT_LT(row, whole - std::min(300 - line, 3)) << "round " << round;
    }
}

TEST(OwnViewTest, AClickBesideTheTextSelectsNothingAnyMore) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    Shown shown("one\ntwo\nthree");
    vermilion::ui::LineNumbers numbers(shown.view, [] { return 3; });
    numbers.measure();
    own_view_set_columns(shown.view, {&numbers}, nullptr);
    diff_pixels::wait_drawn(shown.view);
    shown.text.select({0, 6});
    g_signal_emit_by_name(controller_of(shown.view, GTK_TYPE_GESTURE_CLICK), "pressed", 1, 3.0,
                          own_view_row_height(shown.view) * 1.5);
    EXPECT_TRUE(shown.text.selection().empty());
    EXPECT_EQ(shown.text.selection().cursor, 4);
    own_view_set_columns(shown.view, {}, nullptr);
}

TEST(OwnViewTest, KeysScrollAndWithShiftTheySelect) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    const Shown shown(many_lines(500));
    const auto key = [&shown](guint value, int held = 0) {
        const bool taken = own_view_key(shown.view, value, static_cast<GdkModifierType>(held));
        diff_pixels::wait_drawn(shown.view);
        return taken;
    };
    EXPECT_TRUE(key(GDK_KEY_Down));
    EXPECT_TRUE(key(GDK_KEY_KP_Down));
    EXPECT_EQ(shown.rows_above_top(), 2);
    EXPECT_TRUE(shown.text.selection().empty());
    const int whole = own_view_scroll(shown.view).whole_rows();
    key(GDK_KEY_Page_Down);
    EXPECT_EQ(shown.rows_above_top(), whole + 1);
    key(GDK_KEY_End, GDK_CONTROL_MASK);
    EXPECT_NEAR(gtk_adjustment_get_value(shown.down()), shown.end(), 0.01);
    key(GDK_KEY_Home, GDK_CONTROL_MASK);
    EXPECT_EQ(shown.rows_above_top(), 0);
    key(GDK_KEY_End, GDK_SHIFT_MASK | GDK_CONTROL_MASK);
    EXPECT_EQ(shown.text.selection().end(), shown.text.characters());
    EXPECT_GT(shown.rows_above_top(), 300); // the cursor is in view
    key(GDK_KEY_a, GDK_SHIFT_MASK | GDK_CONTROL_MASK);
    EXPECT_TRUE(shown.text.selection().empty());
    key(GDK_KEY_A, GDK_CONTROL_MASK); // with Caps Lock
    EXPECT_EQ(shown.text.selection().end(), shown.text.characters());
    key(GDK_KEY_backslash, GDK_CONTROL_MASK);
    EXPECT_TRUE(shown.text.selection().empty());
    key(GDK_KEY_slash, GDK_CONTROL_MASK);
    EXPECT_EQ(shown.text.selection().end(), shown.text.characters());
    EXPECT_FALSE(key(GDK_KEY_x));
    EXPECT_FALSE(key(GDK_KEY_Down, GDK_ALT_MASK));
}

TEST(OwnViewTest, TheMenuCopiesAndSelectsAll) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    const Shown shown("one\ntwo");
    GtkWidget* menu = nullptr;
    const auto opened = [&shown, &menu] {
        menu = gtk_widget_get_last_child(shown.view);
        return GTK_IS_POPOVER_MENU(menu) && gtk_widget_get_visible(menu) != FALSE;
    };
    g_signal_emit_by_name(controller_of(shown.view, GTK_TYPE_GESTURE_CLICK, GDK_BUTTON_SECONDARY),
                          "pressed", 1, 20.0, 5.0);
    EXPECT_TRUE(opened());
    gtk_widget_activate_action(shown.view, "selection.select-all", nullptr);
    EXPECT_EQ(shown.text.selection().end(), 7);
    diff_pixels::wait_drawn(shown.view);
    gtk_popover_popdown(GTK_POPOVER(menu));
    diff_pixels::wait_drawn(shown.view);
    EXPECT_FALSE(opened());
    EXPECT_TRUE(own_view_key(shown.view, GDK_KEY_F10, GDK_SHIFT_MASK));
    EXPECT_TRUE(opened()); // and the view goes with it open
}

// The theme's own colours, with the keyboard and without it, on the letters too.
TEST(OwnViewTest, TheSelectionHasTheThemesColours) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    GtkCssProvider* provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(
        provider, "textview text selection { background-color: #0000FF; color: #00FF00; }"
                  "textview text selection:focus-within { background-color: #FF0000; }");
    GdkDisplay* display = gdk_display_get_default();
    gtk_style_context_add_provider_for_display(display, GTK_STYLE_PROVIDER(provider),
                                               GTK_STYLE_PROVIDER_PRIORITY_USER);
    {
        Shown shown("\u2588\u2588     text"); // full blocks: all of it is the letters' colour
        shown.text.select({1, 7});
        gtk_window_set_focus(GTK_WINDOW(gtk_widget_get_root(shown.view)), nullptr);
        diff_pixels::wait_drawn(shown.view);
        const auto x_of = [&shown](int place) {
            return static_cast<int>(point_of(shown, place).x + 4);
        };
        const int y = static_cast<int>(own_view_row_height(shown.view) / 2);
        diff_pixels::Picture picture = diff_pixels::picture_of(shown.view);
        EXPECT_EQ(picture.at(x_of(1), y), "#00FF00");
        EXPECT_EQ(picture.at(x_of(4), y), "#0000FF");
        EXPECT_NE(picture.at(x_of(0), y), "#00FF00");
        gtk_widget_grab_focus(shown.view);
        for (int i = 0; i < 100 && gtk_widget_has_focus(shown.view) == FALSE; ++i) {
            diff_pixels::spin(10);
        }
        diff_pixels::wait_drawn(shown.view);
        if (gtk_widget_has_focus(shown.view) != FALSE) { // not every display gives a window it
            picture = diff_pixels::picture_of(shown.view);
            EXPECT_EQ(picture.at(x_of(4), y), "#FF0000");
        }
    }
    gtk_style_context_remove_provider_for_display(display, GTK_STYLE_PROVIDER(provider));
    g_object_unref(provider);
}

// In text of both directions one row can have two parts that are selected, and a picture that is
// drawn again takes the letters from the one before.
TEST(OwnViewTest, EveryPartOfASelectionKeepsItsLetters) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    GtkCssProvider* provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(
        provider, "textview text selection { background-color: #0000FF; color: #00FF00; }");
    GdkDisplay* display = gdk_display_get_default();
    gtk_style_context_add_provider_for_display(display, GTK_STYLE_PROVIDER(provider),
                                               GTK_STYLE_PROVIDER_PRIORITY_USER);
    {
        Shown shown("abc \u05d0\u05d1\u05d2\u05d3\u05d4 def");
        shown.text.select({1, 7});
        ASSERT_EQ(own_view_layout(shown.view).line(0)->stretches(0, 1, 7).size(), 2U);
        const auto picture = [&shown] {
            diff_pixels::wait_drawn(shown.view);
            return diff_pixels::picture_of(shown.view).bytes;
        };
        const std::vector<guchar> first = picture();
        for (int i = 0; i < 3; ++i) {
            EXPECT_EQ(picture(), first);
        }
        own_view_look_again(shown.view, 0, 1); // painted anew
        EXPECT_EQ(picture(), first);
    }
    gtk_style_context_remove_provider_for_display(display, GTK_STYLE_PROVIDER(provider));
    g_object_unref(provider);
}

std::string clipboard_of(const Shown& shown) {
    std::string got;
    gdk_clipboard_read_text_async(
        gtk_widget_get_clipboard(shown.view), nullptr,
        [](GObject* clipboard, GAsyncResult* result, gpointer data) {
            char* text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(clipboard), result, nullptr);
            *static_cast<std::string*>(data) = text != nullptr ? text : "(nothing)";
            g_free(text);
        },
        &got);
    diff_pixels::spin_until([&got] { return !got.empty(); });
    return got;
}

TEST(OwnViewTest, CopyGivesThePlainTextThatIsInView) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    Shown shown("one\ntwo\nthree\nfour\nfive");
    const auto copied = [&shown](int from, int to) {
        shown.text.select({from, to});
        own_view_key(shown.view, GDK_KEY_c, GDK_CONTROL_MASK);
        return clipboard_of(shown);
    };
    EXPECT_EQ(copied(2, 9), "e\ntwo\nt");
    // Lines that are folded away are not in it, wherever they stand.
    own_view_layout(shown.view).hide(1, 3);
    EXPECT_EQ(copied(2, 16), "e\nfo");
    EXPECT_EQ(copied(0, 23), "one\nfour\nfive");
    own_view_layout(shown.view).show(0, 5);
    own_view_layout(shown.view).hide(4, 5);
    EXPECT_EQ(copied(14, 23), "four\n");
}

TEST(OwnViewTest, LooksAreDrawnAndTheSelectionCoversMarks) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    Shown shown("plain\nmarked words\n\nend");
    const GdkRGBA ground = diff_pixels::rgba("#00FF00");
    vermilion::ui::OwnViewLooks looks;
    looks.ground = [&ground](int line) { return line == 2 ? &ground : nullptr; };
    looks.marks = [](int line, std::vector<vermilion::ui::OwnViewMark>& marks) {
        if (line == 1) {
            marks.push_back({0, 6, diff_pixels::rgba("#0000FF")});
        }
    };
    looks.letters = [](int line) -> PangoAttrList* {
        if (line != 1) {
            return nullptr;
        }
        PangoAttrList* list = pango_attr_list_new();
        PangoAttribute* large = pango_attr_scale_new(3);
        large->start_index = 7;
        pango_attr_list_insert(list, large);
        return list;
    };
    const double plain = own_view_layout(shown.view).line(1)->right(0);
    own_view_set_looks(shown.view, looks);
    diff_pixels::wait_drawn(shown.view);
    EXPECT_GT(own_view_layout(shown.view).line(1)->right(0), plain * 1.5);
    const auto height = static_cast<int>(own_view_row_height(shown.view));
    const int width = gtk_widget_get_width(shown.view);
    diff_pixels::Picture picture = diff_pixels::picture_of(shown.view);
    EXPECT_EQ(picture.at(width - 5, height * 2 + 2), "#00FF00"); // an empty line's too
    EXPECT_NE(picture.at(width - 5, height + 2), "#00FF00");
    EXPECT_EQ(picture.at(7, height + 1), "#0000FF");
    shown.text.select({6, 12});
    diff_pixels::wait_drawn(shown.view);
    picture = diff_pixels::picture_of(shown.view);
    EXPECT_NE(picture.at(7, height + 1), "#0000FF");
    own_view_set_looks(shown.view, {});
}

TEST(OwnViewTest, TheGutterStandsBesideItsLines) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    Shown shown(many_lines(500));
    TextLayout& layout = own_view_layout(shown.view);
    vermilion::ui::LineNumbers numbers(shown.view, [&layout] { return layout.lines(); });
    numbers.measure();
    const double room = layout.room().width;
    own_view_set_columns(shown.view, {&numbers}, nullptr);
    diff_pixels::wait_drawn(shown.view);
    GtkWidget* gutter = own_view_gutter(shown.view);
    ASSERT_NE(gutter, nullptr);
    EXPECT_GT(numbers.width(), 0);
    EXPECT_EQ(gtk_widget_get_width(gutter), numbers.width());
    EXPECT_EQ(layout.room().width, room - numbers.width());
    // The first line is wrapped, and the view begins in its second row.
    shown.scroll_by(own_view_row_height(shown.view));
    const auto lines = vermilion::ui::gutter_text_of(shown.view, shown.text)->lines_in_view();
    const auto height = static_cast<int>(own_view_row_height(shown.view));
    ASSERT_GT(lines.size(), 3U);
    EXPECT_EQ(lines[0].number, 0);
    EXPECT_EQ(lines[0].top, -height);
    EXPECT_EQ(lines[0].height, layout.line(0)->rows() * height);
    EXPECT_EQ(lines[1].top, lines[0].top + lines[0].height);
    // A click on a number goes to its line, two select it, and with Shift it reaches there.
    const auto click = [&](std::size_t line, int presses, GdkModifierType keys) {
        return vermilion::ui::text_gutter_press(gutter, 5, lines[line].top + 2, presses, keys);
    };
    EXPECT_TRUE(click(1, 1, GDK_NO_MODIFIER_MASK));
    EXPECT_EQ(shown.text.selection().cursor, shown.text.line_start(1));
    EXPECT_TRUE(click(1, 2, GDK_NO_MODIFIER_MASK));
    EXPECT_EQ(selected(shown), "1 short");
    EXPECT_TRUE(click(2, 1, GDK_SHIFT_MASK));
    EXPECT_EQ(selected(shown), "1 short\n2 short");
    // Folded lines have no number.
    layout.hide(1, 3);
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(vermilion::ui::gutter_text_of(shown.view, shown.text)->lines_in_view()[1].number, 3);
    // Beside a wrapped text the letters begin behind the gutter.
    EXPECT_EQ(own_view_place_at(shown.view, 0, 1),
              shown.text.line_start(0) + layout.line(0)->row_start(1));
    own_view_set_columns(shown.view, {}, nullptr);
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(layout.room().width, room);
}

// As GTK asks for a screen reader.
struct Heard {
    std::string text;
    unsigned int start = 0;
    unsigned int end = 0;
};

Heard heard_at(const Shown& shown, unsigned int place, GtkAccessibleTextGranularity what) {
    Heard heard;
    auto* functions = static_cast<GtkAccessibleTextInterface*>(
        g_type_interface_peek(G_OBJECT_GET_CLASS(shown.view), GTK_TYPE_ACCESSIBLE_TEXT));
    GBytes* bytes = functions->get_contents_at(GTK_ACCESSIBLE_TEXT(shown.view), place, what,
                                               &heard.start, &heard.end);
    heard.text = static_cast<const char*>(g_bytes_get_data(bytes, nullptr));
    g_bytes_unref(bytes);
    return heard;
}

TEST(OwnViewTest, AScreenReaderHearsWordsAndLines) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    Shown shown("One two. Three\nzażółć\n\nend");
    EXPECT_EQ(heard_at(shown, 5, GTK_ACCESSIBLE_TEXT_GRANULARITY_CHARACTER).text, "w");
    EXPECT_EQ(heard_at(shown, 5, GTK_ACCESSIBLE_TEXT_GRANULARITY_WORD).text, "two. ");
    EXPECT_EQ(heard_at(shown, 2, GTK_ACCESSIBLE_TEXT_GRANULARITY_SENTENCE).text, "One two. ");
    const Heard line = heard_at(shown, 17, GTK_ACCESSIBLE_TEXT_GRANULARITY_LINE);
    EXPECT_EQ(line.text, "zażółć\n");
    EXPECT_EQ(line.start, 15U);
    EXPECT_EQ(line.end, 22U);
    EXPECT_EQ(heard_at(shown, 22, GTK_ACCESSIBLE_TEXT_GRANULARITY_LINE).text, "\n");
    // Places outside, also those that a number below 0 becomes.
    for (const unsigned int far : {26U, 27U, 100000U, G_MAXUINT, 0x80000000U}) {
        for (int what = GTK_ACCESSIBLE_TEXT_GRANULARITY_CHARACTER;
             what <= GTK_ACCESSIBLE_TEXT_GRANULARITY_PARAGRAPH; ++what) {
            const Heard heard =
                heard_at(shown, far, static_cast<GtkAccessibleTextGranularity>(what));
            EXPECT_EQ(heard.end, 26U);
        }
    }
    shown.text.load("");
    EXPECT_EQ(heard_at(shown, 3, GTK_ACCESSIBLE_TEXT_GRANULARITY_WORD).text, "");
}

} // namespace

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    g_display = gtk_init_check() != FALSE;
    return RUN_ALL_TESTS();
}
