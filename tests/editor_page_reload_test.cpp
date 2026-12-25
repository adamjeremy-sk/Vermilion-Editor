// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for what a reload does to the window around it: the bar above the text, and the keys that
// are pressed meanwhile. On a real display, in a window that is shown.

#include <gtest/gtest.h>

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
