// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of reading a clipboard that this program holds itself, on a real display. A text of another
// program, and one that never comes, are tried with xclip by the stress scripts.

#include "ui/clipboard_reader.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <string>

namespace {

using vermilion::ClipboardText;

class ClipboardReaderTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!gtk_init_check()) {
            GTEST_SKIP() << "no display";
        }
        clipboard_ = gdk_display_get_clipboard(gdk_display_get_default());
    }

    GdkClipboard* clipboard_ = nullptr;
};

TEST_F(ClipboardReaderTest, ATextOfOurOwnComesAtOnce) {
    gdk_clipboard_set_text(clipboard_, "caf\xc3\xa9\n");
    EXPECT_TRUE(vermilion::ui::clipboard_has_text(clipboard_));
    std::string got;
    vermilion::ui::read_clipboard(clipboard_,
                                  [&got](const ClipboardText& text) { got = *text.text; });
    EXPECT_EQ(got, "caf\xc3\xa9\n");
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
