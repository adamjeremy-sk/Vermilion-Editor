// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the version of a file that a bar tells of, and for a reload from another place.

#include "own_text_util.h"
#include "read_back_test_util.h"

namespace {

using vermilion::test::type_in;

using namespace read_back_test; // NOLINT: the names of the fixture

class ChangeBarTest : public ReadBackTest {
protected:
    vermilion::ui::EditorPage* page() { return tabs_->editor(id_); }
    void change(const std::string& bytes) {
        write_file(path_, bytes);
        external_->check(id_);
        ASSERT_TRUE(pump_until([this] { return page()->banner_visible(); }));
    }
    void click(const std::string& label) {
        GtkWidget* button = button_in(page()->widget(), label);
        ASSERT_NE(button, nullptr) << label;
        g_signal_emit_by_name(button, "clicked");
    }
};

// COMPARE-5 of 0.9.1: Keep mine was held against the version of an earlier bar, and the bar came
// back at once.
TEST_F(ChangeBarTest, KeepMineIsAboutTheBarThatIsThere) {
    watch();
    change("theirs\n");
    click("Reload");
    ASSERT_TRUE(pump_until([this] { return page()->text() == "theirs\n"; }));
    change(std::string("bin\0ary", 7));
    click("Keep mine");
    ASSERT_TRUE(pump_until([this] { return !page()->banner_visible(); }));
    spin(300);
    external_->check(id_);
    spin(300);
    EXPECT_FALSE(page()->banner_visible());
}

// The edit was undone while the bar stood: what is kept is in no file all the same.
TEST_F(ChangeBarTest, KeepMineOnATextWithoutEditsNeedsASave) {
    watch();
    change("theirs\n");
    document().undo(); // the words that open() types
    ASSERT_FALSE(list_.find(id_)->modified);
    click("Keep mine");
    ASSERT_TRUE(pump_until([this] { return !page()->banner_visible(); }));
    EXPECT_TRUE(list_.find(id_)->modified);
}

// A link that leads to another release: an unedited document follows it and says so, and a save
// goes there from then on.
TEST_F(ChangeBarTest, AReloadFromAnotherPlaceSaysWhere) {
    fs::create_directory(folder_ + "/r1");
    fs::create_directory(folder_ + "/r2");
    write_file(folder_ + "/r1/a.txt", "one\n");
    write_file(folder_ + "/r2/a.txt", "release two\n");
    fs::create_directory_symlink("r1", folder_ + "/current");
    path_ = folder_ + "/current/a.txt";
    open();
    document().undo(); // the words that open() types
    ASSERT_FALSE(list_.find(id_)->modified);
    watch();
    messages_.clear();
    fs::remove(folder_ + "/current");
    fs::create_directory_symlink("r2", folder_ + "/current");
    external_->check(id_);
    ASSERT_TRUE(pump_until([this] { return page()->text() == "release two\n"; }));
    const std::string place = fs::canonical(folder_).string() + "/r2/a.txt";
    EXPECT_EQ(page()->place().target, place);
    type_in(document(), "x");
    EXPECT_TRUE(save_and_wait());
    EXPECT_EQ(read_file(place), "xrelease two\n");
    EXPECT_EQ(read_file(folder_ + "/r1/a.txt"), "one\n");
}

} // namespace
