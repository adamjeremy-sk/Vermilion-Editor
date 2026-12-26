// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for what a reload does to the window around it: the bar above the text, and the keys that
// are pressed meanwhile. On a real display, in a window that is shown.

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <string>

#include "read_back_test_util.h"
#include "ui/banner_offer.h"
#include "ui/editor_page.h"

using namespace read_back_test; // NOLINT: the names of the fixture

namespace {

long resident_mb() {
    std::ifstream status("/proc/self/statm");
    long all = 0;
    long resident = 0;
    status >> all >> resident;
    return resident * (sysconf(_SC_PAGESIZE) / 1024) / 1024;
}

class ReloadTest : public ReadBackTest {
protected:
    void SetUp() override {
        ReadBackTest::SetUp();
        if (IsSkipped()) {
            return;
        }
        gtk_window_set_default_size(parent_, 900, 700);
        gtk_window_set_child(parent_, tabs_->widget());
        gtk_window_present(parent_);
    }

    void open_bytes(const std::string& bytes) {
        path_ = folder_ + "/log.txt";
        write_file(path_, bytes);
        open();
    }

    ScanResult scan() {
        std::optional<ScanResult> found;
        vermilion::ui::FileProbe reading(
            path_,
            vermilion::ui::FileProbe::Callbacks{
                [](int) {},
                [&found](const vermilion::ui::FileProbe::Result& result) { found = result.scan; }});
        EXPECT_TRUE(pump_until([&found] { return found.has_value(); }));
        return *found;
    }

    std::string text() const { return tabs_->editor(id_)->text(); }

    // The line at the top of the view, whole or not.
    static int first_line(GtkTextView* view) {
        GdkRectangle visible;
        gtk_text_view_get_visible_rect(view, &visible);
        GtkTextIter at;
        gtk_text_view_get_line_at_y(view, &at, visible.y, nullptr);
        return gtk_text_iter_get_line(&at);
    }

    // GTK gives the lines their heights while nothing else is to be done, on a busy computer for
    // many seconds; until then the lines above the view still push it down.
    void wait_for_heights(GtkTextView* view) {
        int line = 0;
        const auto measured = [this, view, &line] {
            const int lines = gtk_text_buffer_get_line_count(buffer());
            for (; line < lines; ++line) {
                GtkTextIter at;
                gtk_text_buffer_get_iter_at_line(buffer(), &at, line);
                int y = 0;
                int height = 0;
                gtk_text_view_get_line_yrange(view, &at, &y, &height);
                if (height == 0) {
                    return false;
                }
            }
            return true;
        };
        EXPECT_TRUE(pump_until(measured, 60));
        spin(300); // and the scroll bar follows
    }
};

// GTK laid the new lines out over and over when the bar went while they came in: the file of 6 MB
// took more than 1.4 GB, once until the system ended the program.
TEST_F(ReloadTest, AReloadUnderTheBarNeedsNoMemoryOfItsOwn) {
    std::string lines;
    for (int i = 0; i < 85000; ++i) {
        lines +=
            "line " + std::to_string(i) + " of a log that another program writes, all day long\n";
    }
    open_bytes(lines);
    vermilion::ui::BannerOffer offer;
    offer.text = "The file changed on disk.";
    offer.primary = "Reload";
    tabs_->editor(id_)->show_banner(offer);
    spin(500);
    const long before = resident_mb();
    write_file(path_, lines + "one more\n");
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    long most = 0;
    for (int i = 0; i < 40 && most < 700; ++i) {
        spin(100);
        most = std::max(most, resident_mb() - before);
    }
    EXPECT_LT(most, 300);
    EXPECT_FALSE(tabs_->editor(id_)->banner_visible());
    EXPECT_EQ(text(), lines + "one more\n");
}

// Nobody asked for the load that happens when another program has written the file, and a person
// may be typing: no key can fall into a time in which the view takes none.
TEST_F(ReloadTest, AReloadIsDoneInOneGo) {
    open_bytes("one\ntwo\n");
    gtk_text_buffer_undo(buffer());
    GtkTextIter place;
    gtk_text_buffer_get_iter_at_offset(buffer(), &place, 3);
    gtk_text_buffer_place_cursor(buffer(), &place);
    write_file(path_, "one\ntwo\nthree\n");
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    const vermilion::ui::EditorPage* page = tabs_->editor(id_); // borrowed
    EXPECT_TRUE(page->quiet());
    EXPECT_TRUE(page->editable());
    EXPECT_EQ(text(), "one\ntwo\nthree\n");
    EXPECT_FALSE(list_.find(id_)->modified);
    gtk_text_buffer_insert_at_cursor(buffer(), "x", -1);
    EXPECT_EQ(text(), "onex\ntwo\nthree\n"); // the cursor is where it was
    EXPECT_TRUE(list_.find(id_)->modified);
    gtk_text_buffer_undo(buffer());
    EXPECT_FALSE(list_.find(id_)->modified);
    EXPECT_FALSE(gtk_text_buffer_get_can_undo(buffer()));
}

// A log that grows: the view stays where the person has put it, also when the next line comes
// before GTK has measured the text again (COMPARE-1 of 0.9.1: it went to the first line and stayed
// there).
TEST_F(ReloadTest, TheViewStaysOverOneReloadAfterAnother) {
    std::string lines;
    for (int i = 0; i < 60000; ++i) {
        lines += "line " + std::to_string(i) + "\n";
    }
    open_bytes(lines);
    gtk_text_buffer_undo(buffer());
    auto* view = GTK_TEXT_VIEW(tabs_->editor(id_)->view());
    GtkTextIter cursor;
    gtk_text_buffer_get_iter_at_line(buffer(), &cursor, 45000);
    gtk_text_buffer_place_cursor(buffer(), &cursor);
    GtkAdjustment* scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view)); // borrowed
    wait_for_heights(view);
    gtk_adjustment_set_value(scroll, gtk_adjustment_get_upper(scroll) / 4 * 3 + 5);
    spin(500);
    const int before = first_line(view);
    ASSERT_GT(before, 44000);
    const double exactly = gtk_adjustment_get_value(scroll);
    for (int i = 0; i < 12; ++i) {
        lines += "one more\n";
        write_file(path_, lines);
        ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
        if (i % 3 != 0) { // after some drawings
            GdkFrameClock* clock = gtk_widget_get_frame_clock(GTK_WIDGET(view)); // borrowed
            const gint64 drawn = gdk_frame_clock_get_frame_counter(clock);
            spin(i % 3 * 60);
            EXPECT_TRUE(pump_until([view, clock, drawn] {
                gtk_widget_queue_draw(GTK_WIDGET(view));
                return gdk_frame_clock_get_frame_counter(clock) > drawn + 2;
            }));
            EXPECT_NEAR(first_line(view), before, 1) << i;
        }
    }
    wait_for_heights(view);
    EXPECT_EQ(first_line(view), before);
    EXPECT_NEAR(gtk_adjustment_get_value(scroll), exactly, 1.0);
    // A file that is short for a moment (COMPARE-8).
    write_file(path_, "line 0\n");
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    spin(200);
    write_file(path_, lines);
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    wait_for_heights(view);
    EXPECT_EQ(first_line(view), before);
    gtk_text_buffer_get_iter_at_mark(buffer(), &cursor, gtk_text_buffer_get_insert(buffer()));
    EXPECT_EQ(gtk_text_iter_get_line(&cursor), 45000);
    // Once the cursor has moved, the next reload keeps the new place.
    gtk_text_buffer_get_start_iter(buffer(), &cursor);
    gtk_text_buffer_place_cursor(buffer(), &cursor);
    gtk_adjustment_set_value(scroll, 0);
    spin(300);
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    spin(500);
    EXPECT_EQ(first_line(view), 0);
}

// A drawing that is due right after the text came in: GTK corrects the scroll bar for it and drops
// its way to the place, and the view stayed at the first line until all of the text was measured.
TEST_F(ReloadTest, TheViewGoesBackAlsoWhenTheScrollBarMovesFirst) {
    std::string lines;
    for (int i = 0; i < 60000; ++i) {
        lines += "line " + std::to_string(i) + "\n";
    }
    open_bytes(lines);
    auto* view = GTK_TEXT_VIEW(tabs_->editor(id_)->view());
    GtkAdjustment* scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view)); // borrowed
    wait_for_heights(view);
    gtk_adjustment_set_value(scroll, gtk_adjustment_get_upper(scroll) / 4 * 3);
    spin(300);
    const int before = first_line(view);
    ASSERT_GT(before, 44000);
    write_file(path_, lines + "one more\n");
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    gtk_adjustment_set_value(scroll, 0);
    int turns = 0;
    // GTK measures 2,000 pixels a turn: a wait for all of the text takes hundreds of turns.
    while (std::abs(first_line(view) - before) > 1 && turns < 50) {
        g_main_context_iteration(nullptr, FALSE);
        ++turns;
    }
    EXPECT_LT(turns, 50);
}

// Bytes that cannot be shown go the long way, which shows them as escapes.
TEST_F(ReloadTest, AReloadWithBytesThatAreNoTextStillEnds) {
    open_bytes("one\n");
    gtk_text_buffer_undo(buffer());
    write_file(path_, std::string("a\0b, and more of it\n", 20));
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    ASSERT_TRUE(pump_until([this] { return tabs_->editor(id_)->quiet(); }));
    EXPECT_NE(text().find("\\00b"), std::string::npos) << text();
    EXPECT_FALSE(tabs_->editor(id_)->editable());
}

} // namespace
