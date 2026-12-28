// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for typewriter mode: the cursor's line is in the middle of the view after every move that
// the keyboard or a command makes, and nothing moves for the mouse. On a real display.

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <cmath>
#include <functional>
#include <memory>
#include <string>

#include "diff_pixels.h"
#include "own_text_util.h"
#include "ui/own_view.h"
#include "ui/own_view_input.h"
#include "ui/typewriter_scroll.h"
#include "ui/view_cursor.h"

namespace {

using vermilion::OwnText;
using vermilion::test::type_in;
using vermilion::ui::TypewriterScroll;

bool g_display = false;

bool pump_until(const std::function<bool()>& done) {
    const gint64 end = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
    while (!done() && g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(500);
    }
    return done();
}

class TypewriterTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() { g_display = gtk_init_check(); }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        window_ = gtk_window_new(); // toplevel; destroyed in TearDown
        gtk_window_set_default_size(GTK_WINDOW(window_), 600, 401);
        GtkWidget* scrolled = gtk_scrolled_window_new();
        view_ = vermilion::ui::own_view_new(text_);
        vermilion::ui::own_view_cursor(view_).set_on(true);
        vermilion::ui::own_view_set_editable(view_, true);
        vermilion::ui::own_view_set_wrap(view_, false);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), view_);
        gtk_window_set_child(GTK_WINDOW(window_), scrolled);
        scroll_ = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view_));
        typewriter_ = std::make_unique<TypewriterScroll>(view_, *text_);
    }

    void TearDown() override {
        typewriter_.reset();
        if (window_ != nullptr) {
            gtk_window_destroy(GTK_WINDOW(window_));
        }
    }

    void lines(int count) {
        std::string text;
        for (int i = 1; i < count; ++i) {
            text += "line " + std::to_string(i) + "\n";
        }
        text += "line " + std::to_string(count);
        text_->load(text);
        go_to(0);
    }

    void show() {
        gtk_window_present(GTK_WINDOW(window_));
        ASSERT_TRUE(pump_until([this] { return gtk_adjustment_get_page_size(scroll_) > 100; }));
        settle();
    }

    // What is laid out next, and what that asks for.
    void settle() {
        diff_pixels::wait_drawn(view_);
        diff_pixels::wait_drawn(view_);
    }

    void go_to(int line) { put_cursor(text_->line_start(line)); }
    void put_cursor(int place) { text_->select({place, place}); }

    // How far the middle of the cursor's row is below the middle of the view, in rows.
    double off_centre() const {
        const GdkRectangle row =
            vermilion::ui::own_view_rectangle_of(view_, text_->selection().cursor);
        return (row.y + row.height / 2.0 - gtk_widget_get_height(view_) / 2.0) / row.height;
    }
    // The view scrolls by whole rows, so a row stands in the middle as near as they allow.
    void expect_centred(const std::string& when = "") const {
        EXPECT_NEAR(off_centre(), 0.0, 1.0) << when;
    }

    double value() const { return gtk_adjustment_get_value(scroll_); }

    GtkWidget* window_ = nullptr;
    std::shared_ptr<OwnText> text_ = std::make_shared<OwnText>();
    GtkWidget* view_ = nullptr;       // borrowed; the window owns it
    GtkAdjustment* scroll_ = nullptr; // borrowed
    std::unique_ptr<TypewriterScroll> typewriter_;
};

TEST_F(TypewriterTest, OffItChangesNothing) {
    lines(300);
    show();
    go_to(150);
    settle();
    EXPECT_EQ(value(), 0.0);
}

TEST_F(TypewriterTest, TheTextStartsAtTheTop) {
    lines(300);
    typewriter_->set(true, false);
    show();
    EXPECT_EQ(value(), 0.0);
    go_to(3);
    settle();
    EXPECT_EQ(value(), 0.0);
    EXPECT_LT(off_centre(), 0.0);
}

TEST_F(TypewriterTest, EveryMoveCentresTheLine) {
    lines(300);
    typewriter_->set(true, false);
    show();
    for (const int line : {150, 151, 40, 290, 120}) {
        go_to(line);
        settle();
        expect_centred("line " + std::to_string(line));
    }
}

// GTK draws after the queued scroll has run, so what is on the screen never shows another place.
TEST_F(TypewriterTest, TheLineIsCentredBeforeTheNextDrawing) {
    lines(300);
    typewriter_->set(true, false);
    show();
    go_to(150);
    settle();
    go_to(151);
    bool drawn = false;
    g_signal_connect_swapped(gtk_widget_get_frame_clock(window_), "before-paint",
                             G_CALLBACK(+[](bool* seen) { *seen = true; }), &drawn);
    gtk_widget_queue_draw(view_);
    while (!drawn) {
        g_main_context_iteration(nullptr, TRUE);
    }
    expect_centred();
    g_signal_handlers_disconnect_by_data(gtk_widget_get_frame_clock(window_), &drawn);
}

TEST_F(TypewriterTest, TheLastLineIsCentredToo) {
    lines(300);
    typewriter_->set(true, false);
    show();
    go_to(299);
    settle();
    expect_centred();
}

TEST_F(TypewriterTest, NewLinesAtTheEndStayInTheMiddle) {
    lines(60);
    typewriter_->set(true, false);
    show();
    go_to(59);
    settle();
    for (int i = 0; i < 20; ++i) {
        put_cursor(text_->characters());
        type_in(*text_, "\nmore");
        settle();
        expect_centred("after " + std::to_string(i + 1) + " lines");
    }
}

TEST_F(TypewriterTest, AShortTextIsNotMoved) {
    lines(3);
    typewriter_->set(true, false);
    show();
    go_to(2);
    settle();
    EXPECT_EQ(value(), 0.0);
}

TEST_F(TypewriterTest, TheRowOfAWrappedLineIsCentred) {
    std::string text;
    for (int i = 0; i < 4000; ++i) {
        text += "word" + std::to_string(i) + " ";
    }
    vermilion::ui::own_view_set_wrap(view_, true);
    text_->load(text);
    typewriter_->set(true, false);
    show();
    put_cursor(static_cast<int>(text.size()) / 2);
    settle();
    EXPECT_GT(value(), 0.0);
    expect_centred();
}

TEST_F(TypewriterTest, APressOfTheMouseMovesNothing) {
    lines(300);
    typewriter_->set(true, false);
    show();
    go_to(150);
    settle();
    const double before = value();
    typewriter_->pointer_pressed();
    go_to(155);
    settle();
    EXPECT_EQ(value(), before);
    typewriter_->pointer_released();
    settle();
    EXPECT_EQ(value(), before);
    go_to(156); // the next key
    settle();
    expect_centred();
}

TEST_F(TypewriterTest, WithTheSecondBoxAClickCentresWhenTheButtonIsLetGo) {
    lines(300);
    typewriter_->set(true, true);
    show();
    go_to(150);
    settle();
    const double before = value();
    typewriter_->pointer_pressed();
    go_to(152);
    go_to(155); // drawn along while the button is down
    settle();
    EXPECT_EQ(value(), before);
    typewriter_->pointer_released();
    settle();
    expect_centred();
}

// The end of a press can be lost, as after a drag that dropped text: a key ends it.
TEST_F(TypewriterTest, AKeyEndsAPressWhoseEndWasLost) {
    lines(300);
    typewriter_->set(true, false);
    show();
    typewriter_->pointer_pressed();
    typewriter_->key_pressed();
    go_to(150);
    settle();
    expect_centred();
}

TEST_F(TypewriterTest, TheWheelScrollsUntilTheCursorMoves) {
    lines(300);
    typewriter_->set(true, false);
    show();
    go_to(150);
    settle();
    gtk_adjustment_set_value(scroll_, 40.0);
    settle();
    EXPECT_EQ(value(), 40.0);
    go_to(151);
    settle();
    expect_centred();
}

TEST_F(TypewriterTest, APasteOfAnyLengthEndsInTheMiddle) {
    lines(100);
    typewriter_->set(true, false);
    show();
    for (const int count : {1, 3, 20, 60, 2000}) {
        go_to(50);
        settle();
        std::string pasted;
        for (int i = 0; i < count; ++i) {
            pasted += "pasted\n";
        }
        type_in(*text_, pasted);
        settle();
        expect_centred(std::to_string(count) + " lines");
        text_->undo();
        settle();
        expect_centred(std::to_string(count) + " lines, undone");
        text_->redo();
        settle();
        expect_centred(std::to_string(count) + " lines, done again");
        text_->undo();
        settle();
    }
}

// Page Down on the last line has nowhere to go but into the space below it.
TEST_F(TypewriterTest, PageUpMovesAtOnceAfterPagesDownAtTheEnd) {
    lines(300);
    typewriter_->set(true, false);
    show();
    go_to(299);
    settle();
    const auto page = [this](int count) {
        vermilion::ui::own_view_key(view_, count > 0 ? GDK_KEY_Page_Down : GDK_KEY_Page_Up,
                                    static_cast<GdkModifierType>(0));
        settle();
    };
    const auto line = [this] { return text_->line_of(text_->selection().cursor); };
    for (int i = 0; i < 4; ++i) {
        page(1);
        EXPECT_EQ(line(), 299);
        expect_centred();
    }
    page(-1);
    EXPECT_LT(line(), 290);
    expect_centred();
}

TEST_F(TypewriterTest, AnotherFontOrWrapKeepsTheLineInTheMiddle) {
    lines(300);
    typewriter_->set(true, false);
    show();
    go_to(150);
    settle();
    GtkCssProvider* font = gtk_css_provider_new(); // full reference
    gtk_style_context_add_provider_for_display(gtk_widget_get_display(window_),
                                               GTK_STYLE_PROVIDER(font),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    gtk_css_provider_load_from_string(font, "textview { font-size: 24px; }");
    settle();
    expect_centred("a larger font");
    gtk_css_provider_load_from_string(font, "textview { font-size: 9px; }");
    settle();
    expect_centred("a smaller font");
    text_->replace(0, 0, std::string(3000, 'w') + " x\n");
    vermilion::ui::own_view_set_wrap(view_, true);
    settle();
    expect_centred("wrapped");
    gtk_style_context_remove_provider_for_display(gtk_widget_get_display(window_),
                                                  GTK_STYLE_PROVIDER(font));
    g_object_unref(font);
}

// The menu's handler puts the cursor where the pointer is, and the menu keeps the button's release
// for itself.
TEST_F(TypewriterTest, TheRightClickMenuMovesNothingAndHoldsNothingUp) {
    lines(300);
    typewriter_->set(true, true);
    show();
    go_to(150);
    settle();
    const double before = value();
    typewriter_->menu_opened();
    go_to(156);
    settle();
    EXPECT_NEAR(value(), before, 1.0);
    go_to(157); // F3, which the text view never hears of
    settle();
    expect_centred();
}

TEST_F(TypewriterTest, APointerThatMovesWithNoButtonDownEndsALostPress) {
    lines(300);
    typewriter_->set(true, false);
    show();
    typewriter_->pointer_pressed();
    typewriter_->pointer_moved(true);
    go_to(150);
    settle();
    EXPECT_NEAR(value(), 0.0, 1.0);
    typewriter_->pointer_moved(false);
    go_to(151);
    settle();
    expect_centred();
}

// A cursor that is put back after a reload has not been moved by anybody.
TEST_F(TypewriterTest, LetGoTakesBackACentringThatIsNotDoneYet) {
    lines(300);
    typewriter_->set(true, false);
    show();
    go_to(150);
    EXPECT_TRUE(typewriter_->holds());
    typewriter_->let_go();
    EXPECT_FALSE(typewriter_->holds());
    gtk_adjustment_set_value(scroll_, 40.0);
    settle();
    EXPECT_NEAR(value(), 40.0, 1.0);
    go_to(151);
    settle();
    EXPECT_TRUE(typewriter_->holds());
    expect_centred();
}

TEST_F(TypewriterTest, TheLineStaysInTheMiddleOfAWindowThatGrows) {
    lines(300);
    typewriter_->set(true, false);
    show();
    go_to(150);
    settle();
    const double page = gtk_adjustment_get_page_size(scroll_);
    gtk_window_set_default_size(GTK_WINDOW(window_), 600, 700);
    ASSERT_TRUE(
        pump_until([this, page] { return gtk_adjustment_get_page_size(scroll_) > page + 200; }));
    settle();
    expect_centred();
}

TEST_F(TypewriterTest, AWindowThatGrowsKeepsWhatTheWheelShows) {
    lines(300);
    typewriter_->set(true, false);
    show();
    go_to(150);
    settle();
    gtk_adjustment_set_value(scroll_, 40.0);
    const double page = gtk_adjustment_get_page_size(scroll_);
    gtk_window_set_default_size(GTK_WINDOW(window_), 600, 700);
    ASSERT_TRUE(
        pump_until([this, page] { return gtk_adjustment_get_page_size(scroll_) > page + 200; }));
    settle();
    EXPECT_NEAR(value(), 40.0, 1.0);
}

TEST_F(TypewriterTest, AJumpInALongTextIsOneScroll) {
    lines(100000);
    typewriter_->set(true, false);
    show();
    int changes = 0;
    g_signal_connect_swapped(scroll_, "changed", G_CALLBACK(+[](int* count) { ++*count; }),
                             &changes);
    go_to(60000);
    for (int i = 0; i < 40; ++i) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(1000);
    }
    EXPECT_LT(changes, 10);
    settle();
    expect_centred();
    g_signal_handlers_disconnect_by_data(scroll_, &changes);
}

// Paragraphs that are many rows high, and not laid out yet, stand above the cursor's.
TEST_F(TypewriterTest, LongParagraphsDoNotPushTheLineAway) {
    std::string text;
    for (int i = 0; i < 40; ++i) {
        for (int word = 0; word < 1500; ++word) {
            text += "word" + std::to_string(word) + " ";
        }
        text += "\n\n";
    }
    vermilion::ui::own_view_set_wrap(view_, true);
    text_->load(text);
    typewriter_->set(true, false);
    show();
    put_cursor(static_cast<int>(text.size()) / 2);
    settle();
    expect_centred();
    for (int i = 0; i < 20; ++i) {
        type_in(*text_, i % 5 == 4 ? "\n" : "x");
        settle();
        expect_centred("after " + std::to_string(i + 1) + " keys");
    }
}

TEST_F(TypewriterTest, TurnedOnItCentresAndTurnedOffItTakesTheSpaceAway) {
    lines(300);
    show();
    go_to(150);
    settle();
    typewriter_->set(true, false);
    settle();
    expect_centred();
    typewriter_->set(false, false);
    settle();
    const double before = value();
    go_to(160);
    settle();
    EXPECT_EQ(value(), before);
}

// The cursor moves while the view is not on the screen: its first drawing shows the right place.
TEST_F(TypewriterTest, AViewThatIsShownLaterShowsTheLineInTheMiddle) {
    lines(300);
    typewriter_->set(true, false);
    go_to(150);
    settle();
    show();
    expect_centred();
}

// The last page is full again, however far down the text stood.
TEST_F(TypewriterTest, TurnedOffAtTheEndTheRoomBelowGoes) {
    lines(300);
    typewriter_->set(true, false);
    show();
    go_to(299);
    settle();
    const double before = value();
    typewriter_->set(false, false);
    settle();
    EXPECT_LT(value(), before - 100);
}

} // namespace
