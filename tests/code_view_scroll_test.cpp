// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests that a code view shows the place it was sent to, also while GTK still measures the lines,
// and that it draws by the scroll bar's value (the tests skip without a display).

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <functional>
#include <string>

#include "ui/code_view.h"
#include "ui/cursor_arrival.h"
#include "ui/editor_scheme.h"
#include "ui/view_place.h"

namespace {

using namespace vermilion::ui;

class CodeViewScrollTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!gtk_init_check()) {
            GTEST_SKIP() << "no display";
        }
        g_object_set(gtk_settings_get_default(), "gtk-cursor-blink", FALSE, nullptr);
        window_ = GTK_WINDOW(gtk_window_new());
        view_ = GTK_TEXT_VIEW(g_object_new(vermilion_code_view_get_type(), nullptr));
        GtkWidget* scrolled = gtk_scrolled_window_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), GTK_WIDGET(view_));
        gtk_window_set_child(window_, scrolled);
        gtk_window_set_default_size(window_, 500, 400);
        CodeView::of(GTK_WIDGET(view_)).set_scheme(editor_scheme(false));
        gtk_window_present(window_);
        spin(200);
    }

    void TearDown() override {
        if (window_ != nullptr) {
            gtk_window_destroy(window_);
            spin(20);
        }
    }

    static void spin(int ms) {
        const gint64 end = g_get_monotonic_time() + ms * G_GINT64_CONSTANT(1000);
        while (g_get_monotonic_time() < end) {
            if (g_main_context_iteration(nullptr, FALSE) == FALSE) {
                g_usleep(500);
            }
        }
    }

    // Runs the main loop until the text has kept its height for 300 ms: every line is measured.
    void measured() const {
        double height = -1;
        for (int i = 0; i < 60 && height != gtk_adjustment_get_upper(bar()); ++i) {
            height = gtk_adjustment_get_upper(bar());
            spin(300);
        }
    }

    void put(int lines) const {
        std::string text;
        for (int i = 0; i < lines; ++i) {
            text += "line " + std::to_string(i) + "\n";
        }
        gtk_text_buffer_set_text(buffer(), text.c_str(), -1);
        GtkTextIter start;
        gtk_text_buffer_get_start_iter(buffer(), &start);
        gtk_text_buffer_place_cursor(buffer(), &start);
    }

    void go_to_end(int count) const {
        g_signal_emit_by_name(view_, "move-cursor", GTK_MOVEMENT_BUFFER_ENDS, count, FALSE);
    }

    bool in_view(const GtkTextIter& place) const {
        GdkRectangle at;
        GdkRectangle visible;
        gtk_text_view_get_iter_location(view_, &place, &at);
        gtk_text_view_get_visible_rect(view_, &visible);
        return at.y >= visible.y && at.y + at.height <= visible.y + visible.height;
    }

    bool cursor_in_view() const {
        GtkTextIter at;
        gtk_text_buffer_get_iter_at_mark(buffer(), &at, gtk_text_buffer_get_insert(buffer()));
        return in_view(at);
    }

    GtkTextBuffer* buffer() const { return gtk_text_view_get_buffer(view_); }
    GtkAdjustment* bar() const { return gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view_)); }

    GtkWindow* window_ = nullptr;
    GtkTextView* view_ = nullptr;
};

TEST_F(CodeViewScrollTest, TheEndOfATextThatIsStillMeasuredComesIntoView) {
    for (const int wait : {0, 20, 120}) {
        put(60000);
        spin(wait);
        go_to_end(1);
        spin(400);
        EXPECT_TRUE(cursor_in_view()) << "after " << wait << " ms";
        measured();
        EXPECT_TRUE(cursor_in_view()) << "after " << wait << " ms, and it stays";
    }
}

TEST_F(CodeViewScrollTest, TheStartComesIntoViewWhileTheLinesAreMeasuredAnew) {
    put(20000);
    go_to_end(1);
    measured();
    ASSERT_TRUE(cursor_in_view());
    gtk_text_view_set_pixels_above_lines(view_, 3); // as another font does: each line is new
    spin(50);
    go_to_end(-1);
    spin(400);
    EXPECT_TRUE(cursor_in_view());
    measured();
    EXPECT_TRUE(cursor_in_view());
    EXPECT_LE(gtk_adjustment_get_value(bar()), 3) << "the space above the first line";
}

TEST_F(CodeViewScrollTest, ALineIsPutWhereItIsWanted) {
    put(60000);
    GtkTextIter line;
    gtk_text_buffer_get_iter_at_line(buffer(), &line, 45000);
    gtk_text_buffer_place_cursor(buffer(), &line);
    bring_into_view(view_, line, {0.0, true, 0.5});
    measured();
    GdkRectangle at;
    GdkRectangle visible;
    gtk_text_buffer_get_iter_at_line(buffer(), &line, 45000);
    gtk_text_view_get_iter_location(view_, &line, &at);
    gtk_text_view_get_visible_rect(view_, &visible);
    EXPECT_NEAR(at.y + at.height / 2, visible.y + visible.height / 2, 2 * at.height);
}

TEST_F(CodeViewScrollTest, WithoutACursorTheEndComesIntoViewToo) {
    gtk_text_view_set_cursor_visible(view_, FALSE);
    put(60000);
    go_to_end(1);
    measured();
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(buffer(), &end);
    EXPECT_TRUE(in_view(end));
}

// COMPARE-2 of 0.10.0: a text that fits takes the place of one that was scrolled. GTK set the
// scroll bar to its beginning before a line of the new text had its height, held the last line for
// the first in view, and drew that at the top.
TEST_F(CodeViewScrollTest, AShortTextInThePlaceOfALongOneIsDrawnFromItsTop) {
    for (const int scrolled : {22, 300, 2000}) {
        put(200);
        measured();
        gtk_adjustment_set_value(bar(), scrolled);
        spin(50);
        GtkTextBuffer* next = gtk_text_buffer_new(nullptr);
        std::string text;
        for (int i = 0; i < 12; ++i) {
            text += "short " + std::to_string(i) + "\n";
        }
        gtk_text_buffer_set_text(next, text.c_str(), -1);
        gtk_text_view_set_buffer(view_, next);
        g_object_unref(next); // the view keeps it
        gtk_adjustment_set_value(bar(), 0);
        measured();
        GdkRectangle visible;
        gtk_text_view_get_visible_rect(view_, &visible);
        EXPECT_EQ(gtk_adjustment_get_value(bar()), 0) << scrolled;
        EXPECT_EQ(visible.y, -gtk_text_view_get_top_margin(view_)) << scrolled;
    }
}

// The person closes the window right after a key: what sees to the scroll goes before the window
// has told everybody.
TEST_F(CodeViewScrollTest, AWindowMayCloseWhileAPlaceIsHeld) {
    put(60000);
    go_to_end(1);
    spin(30);
    gtk_window_destroy(window_);
    window_ = nullptr;
    spin(100);
}

// A reload puts another text in, and typewriter mode holds the line in its own way: the place that
// was held before is no place in it.
TEST_F(CodeViewScrollTest, APlaceThatIsPutBackEndsTheHold) {
    put(3000);
    measured();
    ViewPlace place(view_, GTK_SCROLLED_WINDOW(gtk_widget_get_parent(GTK_WIDGET(view_))));
    GtkTextIter line;
    gtk_text_buffer_get_iter_at_line(buffer(), &line, 20);
    gtk_text_buffer_place_cursor(buffer(), &line);
    const ViewPosition before = place.position();
    bring_into_view(view_, line, {});
    put(3000);
    place.put_back(before, false);
    measured();
    EXPECT_EQ(gtk_adjustment_get_value(bar()), 0) << "not at the end of the new text";
}

} // namespace
