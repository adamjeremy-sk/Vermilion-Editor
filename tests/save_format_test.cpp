// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for a file's format through an edit and a save: the byte-order mark, the line endings and
// the encoding are never part of the text, so no edit can harm them. On a real display.

#include <gtest/gtest.h>

#include <sys/stat.h>

#include <functional>
#include <string>
#include <vector>

#include "read_back_test_util.h"
#include "ui/editor_page.h"
#include "ui/format_commands.h"

using namespace read_back_test; // NOLINT: the names of the fixture
using vermilion::LineEnding;
using vermilion::TextEncoding;

namespace {

std::string wide(const std::string& ascii) {
    std::string bytes;
    for (const char c : ascii) {
        bytes += c;
        bytes += '\0';
    }
    return bytes;
}

class SaveFormatTest : public ReadBackTest {
protected:
    // Opens a file with these bytes in a tab of its own; the fixture types "two\n" at its top.
    void open_bytes(const std::string& name, const std::string& bytes) {
        path_ = folder_ + "/" + name;
        write_file(path_, bytes);
        open();
        keep_right();
    }

    vermilion::ui::FormatCommands formats() {
        return vermilion::ui::FormatCommands(
            parent_, list_, *tabs_,
            {[] {}, [this](const std::string& text) { messages_.push_back(text); }, {}});
    }

    bool modified() const { return list_.find(id_)->modified; }
    std::string text() const { return tabs_->editor(id_)->text(); }
};

// The critical one of the test round of 24 December: whatever was typed at the top of such a file
// went in front of its mark, and a UTF-16 file did not open as text any more.
TEST_F(SaveFormatTest, TypingAtTheTopLeavesTheMarkFirst) {
    open_bytes("u8.txt", "\xEF\xBB\xBFone\n");
    EXPECT_EQ(text(), "two\none\n");
    ASSERT_TRUE(save_and_wait());
    EXPECT_EQ(read_file(path_), "\xEF\xBB\xBFtwo\none\n");
    open_bytes("le.txt", "\xFF\xFE" + wide("one\r\n"));
    ASSERT_TRUE(save_and_wait());
    EXPECT_EQ(read_file(path_), "\xFF\xFE" + wide("two\r\none\r\n"));
    open_bytes("be.txt", std::string("\xFE\xFF\0o\0\n", 6));
    ASSERT_TRUE(save_and_wait());
    EXPECT_EQ(read_file(path_), std::string("\xFE\xFF\0t\0w\0o\0\n\0o\0\n", 14));
}

TEST_F(SaveFormatTest, NoEditTakesTheMarkAway) {
    const std::vector<std::function<void()>> edits = {
        [this] { gtk_text_buffer_set_text(buffer(), "new\n", -1); },
        [this] {
            GtkTextIter start;
            GtkTextIter end;
            gtk_text_buffer_get_bounds(buffer(), &start, &end);
            gtk_text_buffer_delete(buffer(), &start, &end);
        },
        [this] {
            GtkTextIter start;
            gtk_text_buffer_get_start_iter(buffer(), &start);
            gtk_text_buffer_place_cursor(buffer(), &start);
            tabs_->editor(id_)->move_lines(true);
        },
    };
    int number = 0;
    for (const auto& edit : edits) {
        open_bytes("mark" + std::to_string(++number) + ".txt", "\xFF\xFE" + wide("one\n"));
        edit();
        ASSERT_TRUE(save_and_wait());
        const std::string bytes = read_file(path_);
        EXPECT_EQ(bytes.substr(0, 2), "\xFF\xFE");
        EXPECT_EQ(bytes.find("\xFF\xFE", 2), std::string::npos);
        EXPECT_EQ(bytes.size(), 2 + 2 * text().size());
    }
}

// Undo cannot take the choice of an encoding back, so the document stays edited and says what it
// will write.
TEST_F(SaveFormatTest, UndoAfterSaveAsLeavesTextAndFormatInOnePiece) {
    ASSERT_TRUE(save_and_wait());
    vermilion::ui::FormatCommands commands = formats();
    for (const char* encoding : {"utf-16le", "utf-8-bom", "utf-8"}) {
        commands.save_with_encoding(id_, encoding);
        EXPECT_TRUE(modified());
        gtk_text_buffer_undo(buffer());
        EXPECT_TRUE(modified()) << encoding;
        ASSERT_TRUE(save_and_wait());
        gtk_text_buffer_redo(buffer());
        ASSERT_TRUE(save_and_wait());
    }
    EXPECT_EQ(read_file(path_), "two\none\n");
    commands.save_with_encoding(id_, "utf-16le");
    gtk_text_buffer_undo(buffer());
    ASSERT_TRUE(save_and_wait());
    EXPECT_EQ(read_file(path_).substr(0, 2), "\xFF\xFE");
}

// The text has LF alone, whatever the file has, so a line typed into it is one line.
TEST_F(SaveFormatTest, EveryLineEndingIsWrittenOnTheNewLinesToo) {
    open_bytes("cr.txt", "one\rtwo\rthree\r");
    EXPECT_EQ(text(), "two\none\ntwo\nthree\n");
    gtk_text_buffer_insert_at_cursor(buffer(), "\n", -1);
    ASSERT_TRUE(save_and_wait());
    EXPECT_EQ(read_file(path_), "two\r\rone\rtwo\rthree\r");
    open_bytes("crlf.txt", "a\r\nb\r\n");
    ASSERT_TRUE(save_and_wait());
    EXPECT_EQ(read_file(path_), "two\r\na\r\nb\r\n");
    EXPECT_FALSE(modified());
}

// What is pasted from another program can have its line endings.
TEST_F(SaveFormatTest, PastedLineEndingsBecomeLf) {
    gtk_text_buffer_insert_at_cursor(buffer(), "p\r\nq\rr", -1);
    EXPECT_EQ(text(), "two\np\nq\nrone\n");
    GtkTextIter cursor;
    gtk_text_buffer_get_iter_at_mark(buffer(), &cursor, gtk_text_buffer_get_insert(buffer()));
    EXPECT_EQ(gtk_text_iter_get_offset(&cursor), 9);
    gtk_text_buffer_undo(buffer());
    EXPECT_EQ(text().find('p'), std::string::npos);
}

// Counted byte by byte, the line endings of a UTF-16 file without a mark came out as mixed.
TEST_F(SaveFormatTest, ReopenedAsAnotherEncodingTheLineEndingsAreCountedInIt) {
    open_bytes("n.txt", wide("one\r\ntwo\r\n"));
    tabs_->reopen(id_, TextEncoding::Utf16Le);
    ASSERT_TRUE(pump_until([this] { return tabs_->editor(id_)->quiet(); }));
    ASSERT_EQ(text(), "one\ntwo\n");
    EXPECT_EQ(list_.find(id_)->format.line_ending, LineEnding::CrLf);
    EXPECT_FALSE(list_.find(id_)->mixed_line_endings);
    EXPECT_FALSE(list_.find(id_)->read_only);
    gtk_text_buffer_insert_at_cursor(buffer(), "x", -1);
    ASSERT_TRUE(save_and_wait());
    EXPECT_EQ(read_file(path_), wide("xone\r\ntwo\r\n"));
}

// A text that the encoding cannot hold is refused before the file is touched, also where the file
// would be written in place, and the character is named.
TEST_F(SaveFormatTest, ACharacterThatTheEncodingDoesNotHaveLeavesTheFileWhole) {
    const std::string other = folder_ + "/other-name.txt";
    fs::create_hard_link(path_, other);
    gtk_text_buffer_set_text(buffer(), "one\n\u6f22\n", -1);
    formats().save_with_encoding(id_, "windows-1252");
    EXPECT_FALSE(save_and_wait());
    EXPECT_EQ(read_file(path_), "one\n");
    EXPECT_TRUE(modified());
    ASSERT_EQ(errors_.size(), 1U);
    EXPECT_NE(errors_[0].find("\u6f22"), std::string::npos) << errors_[0];
    EXPECT_NE(errors_[0].find("2"), std::string::npos);
}

// A private file that was deleted does not come back open to everybody.
TEST_F(SaveFormatTest, ADeletedFileComesBackWithItsMode) {
    ASSERT_TRUE(save_and_wait());
    ASSERT_EQ(::chmod(path_.c_str(), 0600), 0);
    gtk_text_buffer_insert_at_cursor(buffer(), "x", -1);
    ASSERT_TRUE(save_and_wait());
    fs::remove(path_);
    gtk_text_buffer_insert_at_cursor(buffer(), "y", -1);
    ASSERT_TRUE(save_and_wait());
    struct stat now {};
    ASSERT_EQ(::stat(path_.c_str(), &now), 0);
    EXPECT_EQ(now.st_mode & 0777, 0600U);
}

// Nothing that is typed while the file is written is lost, and it is an edit after the save.
TEST_F(SaveFormatTest, WhatIsTypedDuringASaveStays) {
    std::optional<bool> saved;
    saves_->save(id_, [&saved](bool ok) { saved = ok; });
    const std::string letters = "abcdefghij";
    for (const char letter : letters) {
        EXPECT_TRUE(tabs_->editor(id_)->editable());
        gtk_text_buffer_insert_at_cursor(buffer(), std::string(1, letter).c_str(), 1);
        g_main_context_iteration(nullptr, FALSE);
    }
    ASSERT_TRUE(pump_until([&saved] { return saved.has_value(); }));
    EXPECT_EQ(text(), "two\n" + letters + "one\n");
    EXPECT_EQ(read_file(path_), "two\none\n");
    EXPECT_TRUE(modified());
    ASSERT_TRUE(save_and_wait());
    EXPECT_EQ(read_file(path_), text());
}

} // namespace
