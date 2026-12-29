// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of typing in the view of our own text, with the keys a person presses and an input method
// (they skip without a display).

#include "ui/view_typing.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <string>

#include "diff_pixels.h"
#include "flow/text_wishes.h"
#include "ui/clipboard_reader.h"
#include "ui/own_view.h"
#include "ui/own_view_input.h"
#include "ui/row_scroll.h"
#include "ui/view_clipboard.h"
#include "ui/view_cursor.h"
#include "ui/view_drag.h"

namespace {

using vermilion::OwnText;
using vermilion::TextLayout;
using vermilion::TextSelection;

constexpr int kShift = GDK_SHIFT_MASK;
constexpr int kControl = GDK_CONTROL_MASK;
constexpr int kAlt = GDK_ALT_MASK;

class ViewTypingTest : public testing::Test {
protected:
    static void SetUpTestSuite() { display_ = gtk_init_check() != FALSE; }

    void SetUp() override {
        if (!display_) {
            GTEST_SKIP() << "no display";
        }
        window_ = gtk_window_new();
        gtk_window_set_default_size(GTK_WINDOW(window_), 400, 300);
        GtkWidget* scrolled = gtk_scrolled_window_new();
        view = vermilion::ui::own_view_new(text);
        vermilion::ui::own_view_cursor(view).set_on(true);
        vermilion::ui::own_view_set_editable(view, true);
        vermilion::ui::own_view_set_tab_width(view, 4);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), view);
        gtk_window_set_child(GTK_WINDOW(window_), scrolled);
        gtk_window_present(GTK_WINDOW(window_));
        gtk_widget_grab_focus(view);
        diff_pixels::wait_drawn(view);
    }
    void TearDown() override {
        if (window_ != nullptr) {
            gtk_window_destroy(GTK_WINDOW(window_));
        }
    }

    vermilion::ui::ViewTyping& typing() const { return vermilion::ui::own_view_typing(view); }
    bool key(guint value, int held = 0) const {
        return vermilion::ui::own_view_key(view, value, static_cast<GdkModifierType>(held));
    }
    void type(const std::string& letters) const {
        for (const char letter : letters) {
            typing().put_in(std::string(1, letter).c_str());
        }
    }
    // The text with "|" for the cursor, and with "[" for the other end of what is selected.
    std::string shown() const {
        const TextSelection now = text.selection();
        std::string all = text.piece(0, now.start());
        all += now.empty() || now.cursor == now.start() ? "|" : "[";
        if (!now.empty()) {
            all += text.piece(now.start(), now.end()) + (now.cursor == now.end() ? "|" : "[");
        }
        return all + text.piece(now.end(), text.characters());
    }
    void begin(const std::string& letters, int cursor) {
        text.load(letters);
        text.select({cursor, cursor});
    }

    OwnText text;
    GtkWidget* view = nullptr;

private:
    static inline bool display_ = false;
    GtkWidget* window_ = nullptr;
};

TEST_F(ViewTypingTest, WordsAreStepsOfUndo) {
    type("one two");
    EXPECT_EQ(shown(), "one two|");
    key(GDK_KEY_z, kControl);
    EXPECT_EQ(shown(), "one |");
    key(GDK_KEY_z, kControl);
    EXPECT_EQ(shown(), "|");
    key(GDK_KEY_Z, kControl | kShift);
    key(GDK_KEY_y, kControl);
    EXPECT_EQ(shown(), "one two|");
    text.select({0, 3});
    type("x");
    EXPECT_EQ(shown(), "x| two");
}

TEST_F(ViewTypingTest, KeysOfTheNumberPadAreTheOthersEquals) {
    begin("ab", 1);
    EXPECT_TRUE(key(GDK_KEY_KP_Enter));
    EXPECT_EQ(shown(), "a\n|b");
    EXPECT_TRUE(key(GDK_KEY_KP_Left));
    EXPECT_TRUE(key(GDK_KEY_KP_Delete));
    EXPECT_EQ(shown(), "a|b");
    EXPECT_TRUE(key(GDK_KEY_KP_Insert));
    EXPECT_TRUE(typing().overwrite());
    EXPECT_TRUE(key(GDK_KEY_KP_End));
    EXPECT_EQ(shown(), "ab|");
}

TEST_F(ViewTypingTest, ReturnAndTabIndent) {
    typing().set_auto_indent(true);
    typing().set_types_spaces(true);
    begin("  a  b", 3);
    text.select({3, 5});
    key(GDK_KEY_Return);
    EXPECT_EQ(shown(), "  a\n  |b");
    key(GDK_KEY_Return, kShift); // a plain one
    EXPECT_EQ(shown(), "  a\n  \n|b");
    EXPECT_FALSE(key(GDK_KEY_Return, kControl)); // Insert Page Break is the window's
    key(GDK_KEY_Tab);
    EXPECT_EQ(shown(), "  a\n  \n    |b");
    key(GDK_KEY_ISO_Left_Tab, kShift);
    EXPECT_EQ(shown(), "  a\n  \n|b");
    begin("a\nb", 0);
    text.select({0, 3});
    key(GDK_KEY_Tab);
    EXPECT_EQ(text.all(), "    a\n    b");
    EXPECT_FALSE(key(GDK_KEY_Tab, kControl));
}

TEST_F(ViewTypingTest, BackspaceAndDeleteTakeLettersWordsAndLines) {
    begin("one two\n  three", 11);
    key(GDK_KEY_BackSpace);
    EXPECT_EQ(shown(), "one two\n  |hree");
    key(GDK_KEY_BackSpace, kControl); // the blanks, then the line break
    key(GDK_KEY_BackSpace, kControl);
    EXPECT_EQ(shown(), "one two|hree");
    key(GDK_KEY_BackSpace, kControl);
    EXPECT_EQ(shown(), "one |hree");
    key(GDK_KEY_Delete);
    EXPECT_EQ(shown(), "one |ree");
    key(GDK_KEY_Delete, kControl);
    EXPECT_EQ(shown(), "one |");
    key(GDK_KEY_Delete); // nothing is there
    EXPECT_EQ(shown(), "one |");
    begin("one\ntwo\nthree", 5);
    key(GDK_KEY_Delete, kControl | kShift);
    EXPECT_EQ(shown(), "one\nt|\nthree");
    key(GDK_KEY_Delete, kControl | kShift);
    EXPECT_EQ(shown(), "one\nt|three");
    key(GDK_KEY_BackSpace, kControl | kShift);
    key(GDK_KEY_BackSpace, kControl | kShift);
    EXPECT_EQ(shown(), "one|three");
    text.select({4, 1});
    key(GDK_KEY_BackSpace, kShift); // as without: to help with mistyping
    EXPECT_EQ(shown(), "o|hree");
    EXPECT_FALSE(key(GDK_KEY_Delete, kShift) && text.all() != "ohree"); // Cut
}

TEST_F(ViewTypingTest, LettersThatBelongTogetherGoAsTheScriptWants) {
    begin("ae\u0301", 3); // an accent of its own over the e
    key(GDK_KEY_BackSpace);
    EXPECT_EQ(shown(), "a|");
    begin("\u0e01\u0e33", 2); // Thai: the last sign alone
    key(GDK_KEY_BackSpace);
    EXPECT_EQ(shown(), "\u0e01|");
    begin("e\u0301x", 0);
    key(GDK_KEY_Delete); // forward all of it
    EXPECT_EQ(shown(), "|x");
}

TEST_F(ViewTypingTest, TheCursorGoesByLettersWordsLinesAndPages) {
    std::string lines;
    for (int i = 0; i < 200; ++i) {
        lines += "line_" + std::to_string(i) + " word\n";
    }
    begin(lines, 0);
    key(GDK_KEY_Right);
    key(GDK_KEY_Right, kControl);
    EXPECT_EQ(text.selection(), (TextSelection{6, 6}));
    key(GDK_KEY_Down, kShift);
    EXPECT_EQ(text.selection(), (TextSelection{6, 18}));
    key(GDK_KEY_End);
    EXPECT_EQ(text.selection(), (TextSelection{23, 23}));
    key(GDK_KEY_Up, kControl);
    key(GDK_KEY_Up, kControl);
    EXPECT_EQ(text.selection().cursor, 0);
    diff_pixels::wait_drawn(view);
    const int page = vermilion::ui::own_view_scroll(view).whole_rows() - 1;
    key(GDK_KEY_Page_Down);
    diff_pixels::wait_drawn(view);
    EXPECT_EQ(text.line_of(text.selection().cursor), page);
    EXPECT_EQ(vermilion::ui::own_view_scroll(view).top().line, page);
    EXPECT_FALSE(key(GDK_KEY_Page_Down, kControl)); // the window's: another tab
    key(GDK_KEY_End, kControl);
    diff_pixels::wait_drawn(view);
    EXPECT_EQ(text.selection().cursor, text.characters());
    EXPECT_GT(vermilion::ui::own_view_scroll(view).top().line, 150);
    key(GDK_KEY_Home, kAlt | kShift); // the view alone
    diff_pixels::wait_drawn(view);
    EXPECT_EQ(text.selection().cursor, text.characters());
    EXPECT_EQ(vermilion::ui::own_view_scroll(view).top().line, 0);
}

TEST_F(ViewTypingTest, AltMovesLinesAndWords) {
    begin("one two\nthree", 1);
    key(GDK_KEY_Down, kAlt);
    EXPECT_EQ(text.all(), "three\none two");
    key(GDK_KEY_Up, kAlt);
    EXPECT_EQ(text.all(), "one two\nthree");
    text.select({1, 1});
    key(GDK_KEY_Right, kAlt);
    EXPECT_EQ(text.all(), "two one\nthree");
    begin("a 7", 3);
    key(GDK_KEY_x, kControl | kShift);
    EXPECT_EQ(text.all(), "a 6");
}

TEST_F(ViewTypingTest, OverwritingTakesTheLettersBehindTheCursor) {
    begin("abcd\nef", 1);
    int told = 0;
    typing().set_overwrite_told([&told] { ++told; });
    key(GDK_KEY_Insert);
    EXPECT_EQ(told, 1);
    type("xy");
    EXPECT_EQ(shown(), "axy|d\nef");
    type("zq"); // at the line's end they are put in
    EXPECT_EQ(shown(), "axyzq|\nef");
    key(GDK_KEY_z, kControl);
    EXPECT_EQ(shown(), "a|bcd\nef");
    text.select({0, 2});
    type("1"); // what is selected goes, and nothing more
    EXPECT_EQ(shown(), "1|cd\nef");
    key(GDK_KEY_Insert);
    type("2");
    EXPECT_EQ(shown(), "12|cd\nef");
    typing().set_overwrite_told({});
}

TEST_F(ViewTypingTest, ATextThatIsReadStaysAsItIs) {
    begin("one two", 3);
    vermilion::ui::own_view_set_editable(view, false);
    for (const guint one : {GDK_KEY_BackSpace, GDK_KEY_Delete, GDK_KEY_Return, GDK_KEY_Tab}) {
        key(one);
        key(one, kControl);
    }
    type("x");
    key(GDK_KEY_Down, kAlt);
    EXPECT_EQ(shown(), "one| two");
    key(GDK_KEY_Right); // the cursor goes about in it
    EXPECT_EQ(shown(), "one |two");
}

// What an input method is putting together is seen at the cursor, and is not in the text.
TEST_F(ViewTypingTest, UnfinishedLettersAreShownAndEndWhenTheCursorMoves) {
    begin("one two", 3);
    TextLayout& layout = vermilion::ui::own_view_layout(view);
    const double before = layout.x_of(7);
    vermilion::ui::own_view_show_unfinished(view, 3, "\u3042\u3044", nullptr);
    EXPECT_GT(layout.x_of(7), before + 5);
    EXPECT_EQ(text.all(), "one two");
    diff_pixels::wait_drawn(view); // it can be drawn
    text.replace(0, 0, "x");
    EXPECT_EQ(layout.unfinished().characters, 0);
    diff_pixels::wait_drawn(view);
    EXPECT_EQ(shown(), "xone| two");
}

TEST_F(ViewTypingTest, TheCursorIsPaintedWhereItStands) {
    begin("iiii", 2);
    g_object_set(gtk_widget_get_settings(view), "gtk-cursor-blink", FALSE, nullptr);
    vermilion::ui::own_view_cursor(view).set_colour(GdkRGBA{1, 0, 0, 1});
    const GdkRGBA white{1, 1, 1, 1}; // a picture begins where something is painted
    vermilion::ui::OwnViewLooks looks;
    looks.ground = [&white](int) { return &white; };
    vermilion::ui::own_view_set_looks(view, looks);
    vermilion::ui::own_view_cursor(view).show_without_keyboard();
    const auto red = [this] {
        diff_pixels::wait_drawn(view);
        diff_pixels::Picture picture = diff_pixels::picture_of(view);
        const auto y = static_cast<int>(vermilion::ui::own_view_row_height(view) / 2);
        int found = -1;
        for (int x = 0; x < 200 && found < 0; ++x) {
            found = picture.at(x, y) == "#FF0000" ? x : -1;
        }
        return found;
    };
    const double at =
        vermilion::ui::own_view_scroll(view).left() + vermilion::ui::own_view_layout(view).x_of(2);
    EXPECT_NEAR(red(), at, 1.5);
    text.select({0, 2});
    EXPECT_EQ(red(), -1); // not beside what is selected
    text.select({0, 0});
    EXPECT_GE(red(), 0);
    vermilion::ui::own_view_cursor(view).set_on(false);
    EXPECT_EQ(red(), -1);
    vermilion::ui::own_view_set_looks(view, {});
}

std::string held(GdkClipboard* clipboard) {
    std::string text = "(nothing)";
    vermilion::ui::read_clipboard(clipboard, [&text](const vermilion::ClipboardText& got) {
        text = got.text.value_or("(nothing)");
    });
    return text;
}

TEST_F(ViewTypingTest, CutCopyAndPaste) {
    GdkClipboard* clipboard = gtk_widget_get_clipboard(view);
    begin("one two three", 0);
    text.select({4, 7});
    key(GDK_KEY_c, kControl);
    text.replace(4, 7, "2"); // what was copied stays as it was
    EXPECT_EQ(held(clipboard), "two");
    text.select({0, 5});
    key(GDK_KEY_x, kControl);
    EXPECT_EQ(shown(), "| three");
    EXPECT_EQ(held(clipboard), "one 2");
    key(GDK_KEY_v, kControl);
    EXPECT_EQ(shown(), "one 2| three");
    text.select({3, 0});
    key(GDK_KEY_Insert, kShift);
    EXPECT_EQ(shown(), "one 2| 2 three");
    key(GDK_KEY_z, kControl); // in one step
    EXPECT_EQ(shown(), "|one[ 2 three");
    key(GDK_KEY_Delete, kShift);
    EXPECT_EQ(shown(), "| 2 three");
    EXPECT_EQ(held(clipboard), "one");
    begin("x", 0);
    key(GDK_KEY_x, kControl); // nothing is selected: the clipboard keeps what it has
    EXPECT_EQ(held(clipboard), "one");
    vermilion::ui::own_view_set_editable(view, false);
    text.select({0, 1});
    key(GDK_KEY_v, kControl);
    key(GDK_KEY_x, kControl);
    EXPECT_EQ(text.all(), "x");
    EXPECT_EQ(held(clipboard), "x");
}

// GTK's own writer stood still for ever on X11 when another program took more than 256 KB, so the
// text is written by us, for whoever asks for bytes.
TEST_F(ViewTypingTest, WhatIsCopiedIsWrittenByUs) {
    begin("Zażółć 日本", 0);
    text.select({0, text.characters()});
    const auto content = vermilion::ui::own_view_clipboard(view).selected();
    for (const auto& [type, wanted] :
         {std::pair<const char*, std::string>("text/plain;charset=utf-8", "Zażółć 日本"),
          {"text/plain", ""}}) {
        GOutputStream* to = g_memory_output_stream_new_resizable();
        bool done = false;
        gdk_content_provider_write_mime_type_async(
            content.get(), g_intern_string(type), to, G_PRIORITY_DEFAULT, nullptr,
            [](GObject* from, GAsyncResult* result, gpointer ended) {
                EXPECT_TRUE(gdk_content_provider_write_mime_type_finish(GDK_CONTENT_PROVIDER(from),
                                                                        result, nullptr));
                *static_cast<bool*>(ended) = true;
            },
            &done);
        while (!done) {
            g_main_context_iteration(nullptr, TRUE);
        }
        auto* memory = G_MEMORY_OUTPUT_STREAM(to);
        const std::string got(static_cast<const char*>(g_memory_output_stream_get_data(memory)),
                              g_memory_output_stream_get_data_size(memory));
        if (!wanted.empty()) {
            EXPECT_EQ(got, wanted);
        } else {
            EXPECT_TRUE(g_str_is_ascii(got.c_str())) << got;
        }
        g_object_unref(to);
    }
}

// Shift and Ctrl alone end nothing that is unfinished; an input method that gives a word and goes
// on showing it gives it once more at every reset (ibus).
TEST_F(ViewTypingTest, AFinishedWordIsPutInOnce) {
    begin("", 0);
    vermilion::ui::ViewTyping& typing = vermilion::ui::own_view_typing(view);
    g_signal_emit_by_name(typing.input_method(), "commit", "日本");
    EXPECT_EQ(text.all(), "日本");
    g_signal_emit_by_name(typing.input_method(), "commit", "日本"); // typed without anything shown
    EXPECT_EQ(text.all(), "日本日本");
    key(GDK_KEY_Shift_L, GdkModifierType(0));
    key(GDK_KEY_Control_L, GdkModifierType(0));
    EXPECT_FALSE(typing.has_unfinished());
}

// A view of its own, whose text and window go while the clipboard holds a piece of it.
TEST_F(ViewTypingTest, WhatWasCopiedOutlivesItsTextAndWhatIsSelectedDoesNot) {
    GdkClipboard* clipboard = gtk_widget_get_clipboard(view);
    GdkClipboard* primary = gtk_widget_get_primary_clipboard(view);
    {
        OwnText other;
        other.load("away soon");
        GtkWidget* window = gtk_window_new();
        GtkWidget* its = vermilion::ui::own_view_new(other);
        gtk_window_set_child(GTK_WINDOW(window), its);
        other.select({0, 4});
        vermilion::ui::own_view_clipboard(its).copy();
        vermilion::ui::own_view_clipboard(its).tell_primary();
        gtk_window_destroy(GTK_WINDOW(window));
    }
    EXPECT_EQ(held(clipboard), "away");
    if (gdk_clipboard_is_local(primary) != FALSE) {
        EXPECT_EQ(gdk_clipboard_get_content(primary), nullptr);
    }
}

TEST_F(ViewTypingTest, WhatIsDraggedIsMovedInOneStep) {
    vermilion::ui::ViewDrag& drag = vermilion::ui::own_view_drag(view);
    begin("one two three", 0);
    text.select({0, 4});
    drag.begin_own();
    for (const int onto_itself : {0, 2, 4}) {
        EXPECT_TRUE(drag.put_down(onto_itself, "one ", true));
        drag.end_own(true); // what GTK says even when a drop was refused
        EXPECT_EQ(text.all(), "one two three");
        EXPECT_FALSE(text.can_undo());
        drag.begin_own();
    }
    EXPECT_TRUE(drag.put_down(8, "one ", true));
    drag.end_own(true); // GTK says that it was moved: it is gone already
    EXPECT_EQ(shown(), "two one |three");
    key(GDK_KEY_z, kControl);
    EXPECT_EQ(text.all(), "one two three");
    text.select({8, 13});
    drag.begin_own();
    EXPECT_TRUE(drag.put_down(0, "three", true));
    drag.end_own(true);
    EXPECT_EQ(shown(), "three|one two ");
    text.select({0, 5});
    drag.begin_own();
    EXPECT_TRUE(drag.put_down(8, " three", false)); // copied, with Ctrl
    drag.end_own(false);
    EXPECT_EQ(text.all(), "threeone three two ");
    text.select({0, 5});
    drag.begin_own();
    text.replace(0, 0, "x");
    drag.end_own(true); // to another program, while something was typed at its edge: that stays
    EXPECT_EQ(text.all(), "xone three two ");
    // Another program adds lines behind the one that is held: only what was dragged is moved.
    begin("one\ntwo\nlast\n", 0);
    text.select({8, 13});
    drag.begin_own();
    text.replace(13, 13, "NEW\n");
    EXPECT_TRUE(drag.put_down(0, "last\n", true));
    drag.end_own(true);
    EXPECT_EQ(text.all(), "last\none\ntwo\nNEW\n");
    // Something was typed into it: it is another text now, and nothing is moved.
    text.select({0, 5});
    drag.begin_own();
    text.replace(2, 2, "x");
    EXPECT_TRUE(drag.put_down(9, "last\n", true));
    drag.end_own(true);
    EXPECT_EQ(text.all(), "laxst\none\ntwo\nNEW\n");
    vermilion::ui::own_view_set_editable(view, false);
    EXPECT_FALSE(drag.put_down(0, "x", false));
}

TEST_F(ViewTypingTest, OnlyOnWhatIsSelectedAPressMayBeginADrag) {
    begin("one two\nthree", 0);
    diff_pixels::wait_drawn(view);
    text.select({4, 10});
    TextLayout& layout = vermilion::ui::own_view_layout(view);
    const double left = vermilion::ui::own_view_scroll(view).left();
    const double height = vermilion::ui::own_view_row_height(view);
    const vermilion::ui::ViewDrag& drag = vermilion::ui::own_view_drag(view);
    EXPECT_FALSE(drag.on_selected(left + layout.x_of(2), height / 2));
    EXPECT_TRUE(drag.on_selected(left + layout.x_of(5), height / 2));
    EXPECT_FALSE(drag.on_selected(left + layout.x_of(7) + 40, height / 2));
    EXPECT_TRUE(drag.on_selected(left + layout.x_of(9), height * 1.5));
    EXPECT_FALSE(drag.on_selected(left + layout.x_of(9), height * 5));
}

// As soon as the mouse moves GTK says that it is no click any more: it may be a drag all the same.
TEST_F(ViewTypingTest, APressOnWhatIsSelectedDragsItOrSetsTheCursor) {
    begin("one two three", 0);
    diff_pixels::wait_drawn(view);
    text.select({4, 7});
    GtkEventController* click = nullptr;
    GListModel* all = gtk_widget_observe_controllers(view);
    for (guint i = 0; i < g_list_model_get_n_items(all) && click == nullptr; ++i) {
        auto* one = GTK_EVENT_CONTROLLER(g_list_model_get_item(all, i));
        if (GTK_IS_GESTURE_CLICK(one) &&
            gtk_gesture_single_get_button(GTK_GESTURE_SINGLE(one)) == GDK_BUTTON_PRIMARY) {
            click = one;
        }
        g_object_unref(one); // the view holds it
    }
    g_object_unref(all);
    ASSERT_NE(click, nullptr);
    const double x = vermilion::ui::own_view_scroll(view).left() +
                     vermilion::ui::own_view_layout(view).x_of(5) + 1;
    g_signal_emit_by_name(click, "pressed", 1, x, 5.0);
    g_signal_emit_by_name(click, "stopped");
    EXPECT_TRUE(vermilion::ui::own_view_may_drag(view));
    EXPECT_EQ(text.selection(), (TextSelection{4, 7}));
    g_signal_emit_by_name(click, "released", 1, x, 5.0);
    EXPECT_EQ(text.selection(), (TextSelection{5, 5}));
    text.select({4, 7});
    g_signal_emit_by_name(click, "pressed", 3, x, 5.0); // the third press takes the line
    EXPECT_FALSE(vermilion::ui::own_view_may_drag(view));
    EXPECT_EQ(text.selection(), (TextSelection{0, 13}));
}

TEST_F(ViewTypingTest, TheMenuHasWhatCanBeDone) {
    begin("one", 0);
    text.select({0, 3});
    EXPECT_TRUE(key(GDK_KEY_Menu));
    diff_pixels::wait_drawn(view);
    EXPECT_TRUE(gtk_widget_activate_action(view, "clipboard.cut", nullptr));
    EXPECT_EQ(text.all(), "");
    EXPECT_FALSE(gtk_widget_activate_action(view, "text.redo", nullptr) && !text.all().empty());
    key(GDK_KEY_Menu);
    EXPECT_TRUE(gtk_widget_activate_action(view, "text.undo", nullptr));
    EXPECT_EQ(text.all(), "one");
    key(GDK_KEY_Menu);
    EXPECT_TRUE(gtk_widget_activate_action(view, "selection.delete", nullptr));
    EXPECT_EQ(text.all(), "");
    key(GDK_KEY_period, kControl); // the emoji, and the view goes with them open
    diff_pixels::wait_drawn(view);
}

} // namespace
