// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for what a reload does to the window around it: the bar above the text, and the keys that
// are pressed meanwhile. On a real display, in a window that is shown.

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <string>

#include "flow/banner_offer.h"
#include "own_text_util.h"
#include "read_back_test_util.h"
#include "ui/editor_page.h"
#include "ui/own_view.h"
#include "ui/row_scroll.h"

using namespace read_back_test; // NOLINT: the names of the fixture

namespace {

using vermilion::test::type_in;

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
        vermilion::FileProbe reading(
            path_,
            vermilion::FileProbe::Callbacks{
                [](int) {},
                [&found](const vermilion::FileProbe::Result& result) { found = result.scan; }});
        EXPECT_TRUE(pump_until([&found] { return found.has_value(); }));
        return *found;
    }

    std::string text() const { return tabs_->editor(id_)->text(); }

    // The line at the top of the view.
    static int first_line(GtkWidget* view) {
        return vermilion::ui::own_view_scroll(view).top().line;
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
    vermilion::BannerOffer offer;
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
    document().undo();
    int place = 3;
    document().select({place, place});
    write_file(path_, "one\ntwo\nthree\n");
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    const vermilion::ui::EditorPage* page = tabs_->editor(id_); // borrowed
    EXPECT_TRUE(page->quiet());
    EXPECT_TRUE(page->editable());
    EXPECT_EQ(text(), "one\ntwo\nthree\n");
    EXPECT_FALSE(list_.find(id_)->modified);
    type_in(document(), "x");
    EXPECT_EQ(text(), "onex\ntwo\nthree\n"); // the cursor is where it was
    EXPECT_TRUE(list_.find(id_)->modified);
    document().undo();
    EXPECT_FALSE(list_.find(id_)->modified);
    document().undo(); // behind the reload (Adam, 27 December 2026)
    EXPECT_EQ(text(), "one\ntwo\n");
    EXPECT_TRUE(list_.find(id_)->modified);
    document().redo();
    EXPECT_EQ(text(), "one\ntwo\nthree\n");
    EXPECT_FALSE(list_.find(id_)->modified);
}

// A log that grows: the view stays where the person has put it (COMPARE-1 of 0.9.1: it went to
// the first line and stayed there).
TEST_F(ReloadTest, TheViewStaysOverOneReloadAfterAnother) {
    std::string lines;
    for (int i = 0; i < 60000; ++i) {
        lines += "line " + std::to_string(i) + "\n";
    }
    open_bytes(lines);
    document().undo();
    GtkWidget* view = tabs_->editor(id_)->view();
    int cursor = document().line_start(45000);
    document().select({cursor, cursor});
    GtkAdjustment* scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view)); // borrowed
    spin(100);
    gtk_adjustment_set_value(scroll, gtk_adjustment_get_upper(scroll) / 4 * 3 + 5);
    spin(500);
    const int before = first_line(view);
    ASSERT_GT(before, 44000);
    const double exactly = gtk_adjustment_get_value(scroll);
    for (int i = 0; i < 12; ++i) {
        lines += "one more\n";
        write_file(path_, lines);
        ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
        if (i % 3 != 0) {                                            // after some drawings
            GdkFrameClock* clock = gtk_widget_get_frame_clock(view); // borrowed
            const gint64 drawn = gdk_frame_clock_get_frame_counter(clock);
            spin(i % 3 * 60);
            EXPECT_TRUE(pump_until([view, clock, drawn] {
                gtk_widget_queue_draw(view);
                return gdk_frame_clock_get_frame_counter(clock) > drawn + 2;
            }));
            EXPECT_NEAR(first_line(view), before, 1) << i;
        }
    }
    spin(100);
    EXPECT_EQ(first_line(view), before);
    // What was scrolled beyond a whole row is not kept.
    EXPECT_NEAR(gtk_adjustment_get_value(scroll), exactly,
                vermilion::ui::own_view_row_height(view));
    // A file that is short for a moment (COMPARE-8).
    write_file(path_, "line 0\n");
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    spin(200);
    write_file(path_, lines);
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    spin(100);
    EXPECT_EQ(first_line(view), before);
    cursor = document().selection().cursor;
    EXPECT_EQ(document().line_of(cursor), 45000);
    // Once the cursor has moved, the next reload keeps the new place.
    cursor = 0;
    document().select({cursor, cursor});
    gtk_adjustment_set_value(scroll, 0);
    spin(300);
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    spin(500);
    EXPECT_EQ(first_line(view), 0);
}

// Bytes that cannot be shown go the long way, which shows them as escapes.
TEST_F(ReloadTest, AReloadWithBytesThatAreNoTextStillEnds) {
    open_bytes("one\n");
    document().undo();
    write_file(path_, std::string("a\0b, and more of it\n", 20));
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    ASSERT_TRUE(pump_until([this] { return tabs_->editor(id_)->quiet(); }));
    EXPECT_NE(text().find("\\00b"), std::string::npos) << text();
    EXPECT_FALSE(tabs_->editor(id_)->editable());
}

// Escapes that stand for bytes never come back into a text that can be saved, by Undo or by Redo.
TEST_F(ReloadTest, NoEscapesComeBackBehindAReload) {
    open_bytes("one\n");
    type_in(document(), "x");
    write_file(path_, std::string("a\0b, and more of it\n", 20));
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    ASSERT_TRUE(pump_until([this] { return tabs_->editor(id_)->quiet(); }));
    ASSERT_NE(text().find("\\00b"), std::string::npos) << text();
    EXPECT_FALSE(document().can_undo());
    write_file(path_, "two\n");
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    ASSERT_TRUE(pump_until([this] { return tabs_->editor(id_)->quiet() && text() == "two\n"; }));
    EXPECT_TRUE(tabs_->editor(id_)->editable());
    EXPECT_FALSE(document().can_undo());
    EXPECT_FALSE(document().can_redo());
}

// A file that is read on another thread: the same Undo behind it.
TEST_F(ReloadTest, UndoGoesBehindALargeReload) {
    std::string bytes;
    while (bytes.size() < 12U * 1024 * 1024) {
        bytes += "a line of a large file, as long as lines are\n";
    }
    open_bytes(bytes); // which types a line
    write_file(path_, bytes + "the last\n");
    ASSERT_TRUE(tabs_->reload(id_, scan(), "reloaded"));
    ASSERT_TRUE(pump_until([this] { return tabs_->editor(id_)->quiet(); }));
    EXPECT_TRUE(text() == bytes + "the last\n");
    document().undo();
    EXPECT_TRUE(text() == "two\n" + bytes);
    EXPECT_TRUE(list_.find(id_)->modified);
    document().undo();
    EXPECT_TRUE(text() == bytes);
    EXPECT_TRUE(list_.find(id_)->modified); // the file has a line more
    document().redo();
    document().redo();
    EXPECT_FALSE(list_.find(id_)->modified);
}

} // namespace
