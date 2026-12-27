// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests Paste and the middle button with texts that this program holds itself, on a real display.
// A text of another program, and one that never comes, are tried with xclip by the stress scripts.

#include "ui/clipboard_reader.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <optional>
#include <string>

#include "gtkx/object_ptr.h"
#include "gtkx/string.h"
#include "test_environment.h"
#include "test_resource.h"
#include "ui/editor_text_view.h"

namespace {

using vermilion::ClipboardText;

bool g_display = false;

class ClipboardReaderTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        g_display = gtk_init_check();
        if (g_display) {
            test_resource::register_once();
        }
    }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        window_ = GTK_WINDOW(gtk_window_new());
        const auto buffer =
            vermilion::gtkx::ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr));
        view_ = vermilion::ui::editor_text_view_new(buffer.get());
        gtk_window_set_child(window_, view_);
        gtk_window_present(window_);
        clipboard_ = gtk_widget_get_clipboard(view_);
    }

    void TearDown() override {
        if (window_ != nullptr) {
            gtk_window_destroy(window_);
        }
    }

    GtkTextBuffer* buffer() const { return gtk_text_view_get_buffer(GTK_TEXT_VIEW(view_)); }
    std::string text() const {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_bounds(buffer(), &start, &end);
        return vermilion::gtkx::take_string(gtk_text_buffer_get_text(buffer(), &start, &end, TRUE));
    }
    void put(const std::string& text, int from, int to) const {
        gtk_text_buffer_set_text(buffer(), text.c_str(), -1);
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_iter_at_offset(buffer(), &start, from);
        gtk_text_buffer_get_iter_at_offset(buffer(), &end, to);
        gtk_text_buffer_select_range(buffer(), &end, &start);
    }
    // The clipboard is the display's: a test beside this one may take it in between.
    void paste(const std::string& what) const {
        gdk_clipboard_set_text(clipboard_, what.c_str());
        g_signal_emit_by_name(view_, "paste-clipboard");
    }

    GtkWindow* window_ = nullptr;
    GtkWidget* view_ = nullptr;
    GdkClipboard* clipboard_ = nullptr;
};

TEST_F(ClipboardReaderTest, PasteTakesThePlaceOfTheSelectionInOneStep) {
    put("one two three", 4, 7);
    paste("2");
    EXPECT_EQ(text(), "one 2 three");
    gtk_text_buffer_undo(buffer());
    EXPECT_EQ(text(), "one two three");
    put("ab", 1, 1);
    paste("\xc3\xa9\n");
    EXPECT_EQ(text(), "a\xc3\xa9\nb");
}

TEST_F(ClipboardReaderTest, NothingGoesIntoATextThatIsReadOnly) {
    put("ab", 1, 1);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(view_), FALSE);
    paste("x");
    EXPECT_EQ(text(), "ab");
}

// GTK gives the selection of a text as the whole text.
TEST_F(ClipboardReaderTest, TheSelectionOfAnotherOfOurTextsIsItsSelectionAlone) {
    put("one two three", 4, 7);
    std::optional<std::string> got;
    GdkClipboard* primary = gtk_widget_get_primary_clipboard(view_);
    if (gdk_clipboard_is_local(primary) == FALSE) {
        GTEST_SKIP() << "a test beside this one selects something";
    }
    vermilion::ui::read_clipboard(primary, [&got](const ClipboardText& text) { got = text.text; });
    EXPECT_EQ(got, std::optional<std::string>("two"));
}

TEST_F(ClipboardReaderTest, APictureIsNoText) {
    GValue value = G_VALUE_INIT;
    g_value_init(&value, G_TYPE_INT);
    g_value_set_int(&value, 1);
    gdk_clipboard_set_value(clipboard_, &value);
    g_value_unset(&value);
    int told = 0;
    vermilion::ui::read_clipboard(clipboard_, [&told](const ClipboardText& text) {
        ++told;
        EXPECT_FALSE(text.text);
        EXPECT_EQ(text.miss, vermilion::ClipboardMiss::NoText);
    });
    EXPECT_EQ(told, 1);
}

} // namespace
