// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the commands of the Edit menu that a page carries out itself, and of what its Tab key
// types. On a real display.

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <memory>
#include <string>

#include "core/editor_look.h"
#include "ui/editor_page.h"

namespace {

using vermilion::EditorLook;
using vermilion::IndentStyle;
using vermilion::OwnText;
using vermilion::ui::EditorPage;

class EditorPageEditTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (gtk_init_check() == FALSE) {
            GTEST_SKIP() << "no display";
        }
        page_ = std::make_unique<EditorPage>(EditorPage::Callbacks{
            [] {}, [](int) {}, [](bool) {}, [] {}, [](int) {}, [](vermilion::ui::LoadOutcome) {},
            [] {}, [](vermilion::DocumentSaver::Outcome, const std::string&) {}, [] {}});
    }

    OwnText& document() const { return *page_->document(); }

    // `marked` is the text with the cursor at '|' and the other end of the selection, if there is
    // one, at '^'.
    void put(std::string marked) {
        std::size_t cursor = marked.find('|');
        std::size_t other = marked.find('^');
        marked.erase(std::max(cursor, other == std::string::npos ? 0 : other), 1);
        if (other != std::string::npos) {
            marked.erase(std::min(cursor, other), 1);
            --(cursor < other ? other : cursor);
        } else {
            other = cursor;
        }
        page_->restore_text(marked);
        document().select({static_cast<int>(other), static_cast<int>(cursor)});
    }

    std::string got() const {
        const auto cursor = static_cast<std::size_t>(document().selection().cursor);
        const auto other = static_cast<std::size_t>(document().selection().anchor);
        std::string text = page_->text();
        if (cursor == other) {
            return text.insert(cursor, "|");
        }
        text.insert(std::max(cursor, other), cursor > other ? "|" : "^");
        return text.insert(std::min(cursor, other), cursor > other ? "^" : "|");
    }

    std::string moved(const std::string& marked, bool down) {
        put(marked);
        page_->move_lines(down);
        return got();
    }

    bool types_tabs() const { return page_->status().tabs; }

    std::unique_ptr<EditorPage> page_;
};

// A Redo selects what the command had: with the line selected the next letter took its place.
TEST_F(EditorPageEditTest, ARedoOfAMovedLineSelectsNothing) {
    for (const bool down : {true, false}) {
        const std::string after = moved("one\ntw|o\nthree\n", down);
        document().undo();
        EXPECT_EQ(got(), "one\ntw|o\nthree\n");
        document().redo();
        EXPECT_EQ(got(), after);
    }
}

// The view leaves a line that it moved selected, and the next key typed would replace it.
TEST_F(EditorPageEditTest, TheCursorGoesWithItsLine) {
    EXPECT_EQ(moved("one\ntw|o\nthree\n", false), "tw|o\none\nthree\n");
    EXPECT_EQ(moved("one\ntw|o\nthree\n", true), "one\nthree\ntw|o\n");
    EXPECT_EQ(moved("one\n|two\nthree\n", true), "one\nthree\n|two\n");
}

TEST_F(EditorPageEditTest, TheSelectionGoesWithItsLinesInItsDirection) {
    EXPECT_EQ(moved("one\nt^wo\nth|ree\nfour\n", true), "one\nfour\nt^wo\nth|ree\n");
    EXPECT_EQ(moved("one\nt|wo\nth^ree\nfour\n", false), "t|wo\nth^ree\none\nfour\n");
}

TEST_F(EditorPageEditTest, NothingMovesOverTheEdges) {
    EXPECT_EQ(moved("on|e\ntwo\n", false), "on|e\ntwo\n");
    EXPECT_EQ(moved("one\ntwo|", true), "one\ntwo|");
    EXPECT_EQ(moved("|", false), "|");
    EXPECT_EQ(moved("|", true), "|");
}

TEST_F(EditorPageEditTest, ALastLineWithoutItsEndMovesToo) {
    EXPECT_EQ(moved("one\ntw|o", false), "tw|o\none");
    EXPECT_EQ(moved("on|e\ntwo", true), "two\non|e");
}

TEST_F(EditorPageEditTest, OneUndoBringsTheLineBack) {
    put("one\ntw|o\nthree\n");
    page_->move_lines(false);
    document().undo();
    EXPECT_EQ(page_->text(), "one\ntwo\nthree\n");
}

TEST_F(EditorPageEditTest, APageBreakGoesInAtTheCursor) {
    put("one\n|two\n");
    page_->insert("\f");
    EXPECT_EQ(got(), "one\n\f|two\n");
    document().undo();
    EXPECT_EQ(page_->text(), "one\ntwo\n");
}

TEST_F(EditorPageEditTest, APageBreakComesInThePlaceOfTheSelection) {
    put("one\n^two\nth|ree\n");
    page_->insert("\f");
    EXPECT_EQ(got(), "one\n\f|ree\n");
    document().undo();
    EXPECT_EQ(page_->text(), "one\ntwo\nthree\n");
}

TEST_F(EditorPageEditTest, ATextThatCannotBeEditedStays) {
    put("one\ntw|o\n");
    vermilion::ui::own_view_set_editable(page_->view(), false);
    page_->insert("\f");
    page_->move_lines(false);
    EXPECT_EQ(got(), "one\ntw|o\n");
}

TEST_F(EditorPageEditTest, TheTabKeyFollowsTheTextOrElseTheLook) {
    EXPECT_FALSE(types_tabs());
    page_->restore_text("a {\n\tb;\n}\n");
    page_->guess_language("/x/a.txt");
    EXPECT_TRUE(types_tabs());
    page_->restore_text("a {\n    b;\n}\n");
    page_->guess_language("/x/a.txt");
    EXPECT_FALSE(types_tabs());
    EditorLook look;
    look.indent_with = IndentStyle::Tabs;
    page_->apply_look(look);
    EXPECT_FALSE(types_tabs());
    page_->restore_text("nothing\n");
    page_->guess_language("/x/a.txt");
    EXPECT_TRUE(types_tabs());
    page_->apply_look(EditorLook{});
    EXPECT_FALSE(types_tabs());
}

TEST_F(EditorPageEditTest, AMakefileGetsTabsAsSoonAsItHasItsName) {
    page_->restore_text("all:\n    echo wrong\n");
    page_->guess_language("/x/notes.txt");
    EXPECT_FALSE(types_tabs());
    page_->guess_language("/x/Makefile");
    EXPECT_TRUE(types_tabs());
    page_->apply_look(EditorLook{});
    EXPECT_TRUE(types_tabs());
}

} // namespace
