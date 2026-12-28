// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for whether a document is modified after an Undo or a Redo, with real saves: it is not only
// when its text is what its file holds. On a real display.

#include <gtest/gtest.h>

#include <optional>
#include <random>
#include <string>

#include "own_text_util.h"
#include "read_back_test_util.h"
#include "ui/editor_page.h"

using namespace read_back_test; // NOLINT: the names of the fixture

namespace {

using vermilion::test::set_all;
using vermilion::test::type_in;

class UndoTest : public ReadBackTest {
protected:
    void SetUp() override {
        ReadBackTest::SetUp();
        if (IsSkipped()) {
            return;
        }
        keep_right();
        set_all(document(), "one\ntwo\nthree\n");
        ASSERT_TRUE(save_and_wait());
    }

    std::string text() const { return tabs_->editor(id_)->text(); }
    bool modified() const { return list_.find(id_)->modified; }

    void type(const std::string& words) {
        document().begin_step();
        type_in(document(), words);
        document().end_step();
    }

    void erase(int from, int to) {
        const int begin = from;
        const int end = to;
        document().begin_step();
        document().replace(begin, end, "");
        document().select({begin, begin});
        document().end_step();
    }
};

// GTK 4.14's flag said "not modified" here: the line was on the screen and in no file, and the tab
// closed without a question.
TEST_F(UndoTest, TextThatAnUndoBringsBackIsNotTakenForSaved) {
    erase(4, 8);
    ASSERT_TRUE(save_and_wait());
    ASSERT_EQ(read_file(path_), "one\nthree\n");
    type("x");
    document().undo();
    EXPECT_EQ(text(), "one\nthree\n");
    EXPECT_FALSE(modified());
    document().undo();
    EXPECT_EQ(text(), "one\ntwo\nthree\n");
    EXPECT_TRUE(modified());
    document().redo();
    EXPECT_EQ(text(), "one\nthree\n");
    EXPECT_FALSE(modified());
}

// Typing, deleting, saving, undoing and doing again in any order: a document that shows no star
// has the text of its file.
TEST_F(UndoTest, WithoutAStarTheTextIsTheFiles) {
    std::mt19937 random(20261223);
    std::string saved = text();
    int undone = 0;
    for (int i = 0; i < 1500; ++i) {
        const unsigned what = random() % 100;
        const int length = document().characters();
        if (what < 40) {
            const int at = static_cast<int>(random() % (length + 1u));
            if (random() % 3 == 0) {
                document().select({at, at});
            }
            type(std::string(1, "ab \n"[random() % 4]));
        } else if (what < 55 && length > 2) {
            const int from = static_cast<int>(random() % (length - 1u));
            erase(from, from + 1 + static_cast<int>(random() % 2));
        } else if (what < 80) {
            document().undo();
            ++undone;
            ASSERT_EQ(modified(), text() != saved) << "after an Undo, step " << i;
        } else if (what < 96) {
            document().redo();
        } else {
            ASSERT_TRUE(save_and_wait());
            saved = text();
            ASSERT_EQ(read_file(path_), saved);
        }
        if (!modified()) {
            ASSERT_EQ(text(), saved) << "step " << i;
        }
    }
    EXPECT_GT(undone, 100);
}

TEST_F(UndoTest, AnotherFormatIsNotUndoneByAnUndo) {
    tabs_->editor(id_)->mark_modified(); // as the menus of the encoding and the line endings do
    type("x");
    document().undo();
    EXPECT_EQ(text(), "one\ntwo\nthree\n");
    EXPECT_TRUE(modified());
    ASSERT_TRUE(save_and_wait());
    type("x");
    document().undo();
    EXPECT_FALSE(modified());
}

// Chosen while the save before is still read back: the file has the old format.
class FormatDuringSaveTest : public UndoTest, public ::testing::WithParamInterface<bool> {};
INSTANTIATE_TEST_SUITE_P(BeforeAndAfterTheWriting, FormatDuringSaveTest, ::testing::Bool());

TEST_P(FormatDuringSaveTest, AFormatChosenDuringASaveIsNotTakenForSaved) {
    const bool written = GetParam();
    answer_slowly(5000, go_);
    saves_->save(id_);
    if (written) {
        spin(100);
    }
    tabs_->editor(id_)->mark_modified();
    *go_ = true;
    ASSERT_TRUE(pump_until([this] { return !tabs_->editor(id_)->saving(); }));
    EXPECT_TRUE(modified());
    type("x");
    document().undo();
    EXPECT_TRUE(modified());
}

TEST_F(UndoTest, ALoadedFileIsUnmodifiedAgainInEveryEncoding) {
    for (const std::string& bytes : {std::string("caf\xC3\xA9\n"),
                                     std::string("\xEF\xBB\xBFone\r\n"), std::string("caf\xE9\n"),
                                     std::string("\xFF\xFE"
                                                 "a\0\n\0",
                                                 6)}) {
        path_ = folder_ + "/other.txt";
        write_file(path_, bytes);
        open(); // types a line
        const std::string loaded = text().substr(4);
        EXPECT_TRUE(modified());
        document().undo();
        EXPECT_EQ(text(), loaded);
        EXPECT_FALSE(modified()) << loaded;
        tabs_->close(id_);
    }
}

TEST_F(UndoTest, ARecoveredTextStaysModified) {
    tabs_->editor(id_)->restore_text("one\ntwo\nthree\n");
    type("x");
    document().undo();
    EXPECT_TRUE(modified());
}

// The view's own Undo, which the keys and the menu use: GTK turned it off when the text was changed
// while the view was locked, as a Replace All and a merge do, and left it off.
TEST_F(UndoTest, TheKeysUndoWhatWasDoneUnderTheLock) {
    vermilion::ui::EditorPage* page = tabs_->editor(id_);
    page->set_locked(true);
    type("replaced ");
    gtk_widget_activate_action(page->view(), "text.undo", nullptr);
    EXPECT_NE(text(), "one\ntwo\nthree\n") << "not while it is locked";
    page->set_locked(false);
    gtk_widget_activate_action(page->view(), "text.undo", nullptr);
    EXPECT_EQ(text(), "one\ntwo\nthree\n");
    gtk_widget_activate_action(page->view(), "text.redo", nullptr);
    EXPECT_NE(text(), "one\ntwo\nthree\n");
}

} // namespace
