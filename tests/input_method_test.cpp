// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of what becomes of unfinished letters, with a made-up input method that does what each test
// wants of it. On a real display.

#include <gtest/gtest.h>
#include <gtk/gtk.h>
#include <gtk/gtkimmodule.h>

#include <string>

#include "text/own_text.h"
#include "ui/own_view.h"
#include "ui/view_drag.h"
#include "ui/view_typing.h"

// What it shows, and whether it gives that at a reset, as most do.
static std::string shown_letters;
static bool gives = true;

typedef struct {
    GtkIMContext parent;
} MadeUpMethod;
typedef struct {
    GtkIMContextClass parent;
} MadeUpMethodClass;
G_DEFINE_TYPE(MadeUpMethod, made_up_method, GTK_TYPE_IM_CONTEXT)

static void made_up_method_init(MadeUpMethod* /*self*/) {}

static void made_up_method_class_init(MadeUpMethodClass* klass) {
    klass->parent.reset = [](GtkIMContext* self) {
        const std::string was = shown_letters;
        if (was.empty()) {
            return;
        }
        if (gives) {
            g_signal_emit_by_name(self, "commit", was.c_str());
        }
        shown_letters.clear();
        g_signal_emit_by_name(self, "preedit-changed");
    };
    klass->parent.get_preedit_string = [](GtkIMContext*, char** text, PangoAttrList** looks,
                                          int* cursor) {
        if (text != nullptr) {
            *text = g_strdup(shown_letters.c_str());
        }
        if (looks != nullptr) {
            *looks = pango_attr_list_new();
        }
        if (cursor != nullptr) {
            *cursor = static_cast<int>(g_utf8_strlen(shown_letters.c_str(), -1));
        }
    };
}

namespace {

using vermilion::OwnText;
using vermilion::ui::ViewTyping;

class InputMethodTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (gtk_init_check() == FALSE) {
            GTEST_SKIP() << "no display";
        }
        g_io_extension_point_implement(GTK_IM_MODULE_EXTENSION_POINT_NAME,
                                       made_up_method_get_type(), "made-up", 1);
        view_ = vermilion::ui::own_view_new(text_);
        vermilion::ui::own_view_set_editable(view_, true);
        window_ = gtk_window_new();
        gtk_window_set_child(GTK_WINDOW(window_), view_);
        gtk_window_present(GTK_WINDOW(window_));
        method_ = typing().input_method();
        gtk_im_multicontext_set_context_id(GTK_IM_MULTICONTEXT(method_), "made-up");
        gives = true;
        show("");
    }
    void TearDown() override {
        if (window_ != nullptr) {
            shown_letters.clear();
            gtk_window_destroy(GTK_WINDOW(window_));
        }
    }

    ViewTyping& typing() const { return vermilion::ui::own_view_typing(view_); }
    void show(const char* letters) const {
        shown_letters = letters;
        g_signal_emit_by_name(method_, "preedit-changed");
    }
    static void a_moment() {
        bool over = false;
        g_timeout_add_once(20, [](gpointer done) { *static_cast<bool*>(done) = true; }, &over);
        while (!over) {
            g_main_context_iteration(nullptr, TRUE);
        }
    }
    void give(const char* word) const { g_signal_emit_by_name(method_, "commit", word); }

    OwnText text_;
    GtkWidget* view_ = nullptr;
    GtkWidget* window_ = nullptr;
    GtkIMContext* method_ = nullptr; // borrowed
};

// ibus gives the word, goes on showing it, and gives it once more at the next reset.
TEST_F(InputMethodTest, AWordThatIsStillShownIsPutInOnce) {
    show("日本");
    give("日本");
    EXPECT_FALSE(typing().has_unfinished());
    gtk_im_context_reset(method_); // the view loses the keyboard
    EXPECT_EQ(text_.all(), "日本");
    show("日本"); // the same word is written again
    give("日本");
    EXPECT_EQ(text_.all(), "日本日本");
}

// And at every reset after that, also when something else was typed between.
TEST_F(InputMethodTest, AWordThatIsStillShownIsPutInOnceForAllResets) {
    const auto lose_the_keyboard = [this] { g_signal_emit_by_name(method_, "commit", "日本"); };
    show("日本");
    give("日本");
    lose_the_keyboard(); // an arrow key
    lose_the_keyboard(); // the Find window
    EXPECT_EQ(text_.all(), "日本");
    typing().pressed(GDK_KEY_space, GdkModifierType(0));
    give("　"); // it comes by itself, and the word is still shown
    typing().pressed(GDK_KEY_x, GdkModifierType(0));
    give("x");
    lose_the_keyboard();
    EXPECT_EQ(text_.all(), "日本　x");
    show("本");
    show("日本"); // written again
    give("日本");
    lose_the_keyboard();
    EXPECT_EQ(text_.all(), "日本　x日本");
}

// As GTK's module for ibus does it at a reset: nothing is shown any more, and then the word.
TEST_F(InputMethodTest, AWordThatComesOnceMoreAfterTheEndIsPutInOnce) {
    show("日本");
    give("日本");
    show("");
    give("日本");
    EXPECT_EQ(text_.all(), "日本");
    a_moment();
    give("日本"); // this one is new
    EXPECT_EQ(text_.all(), "日本日本");
}

// Letters that come by themselves are never taken for the repetition of a word.
TEST_F(InputMethodTest, PlainLettersAfterAWordAllCome) {
    show("a");
    give("啊");
    show("");
    a_moment();
    for (const char* letter : {"b", "a", "n", "a", "n", "a"}) {
        give(letter);
    }
    EXPECT_EQ(text_.all(), "啊banana");
    show("a"); // and without a word that nothing is shown any more
    give("啊");
    typing().pressed(GDK_KEY_a, GdkModifierType(0));
    give("a");
    give("a");
    EXPECT_EQ(text_.all(), "啊banana啊aa");
}

// A close and a reload take the letters along, whatever the input method does at a reset.
TEST_F(InputMethodTest, SettledLettersAreInTheText) {
    for (const bool one : {true, false}) {
        text_.load("abc");
        text_.select({3, 3});
        gives = one;
        show("nihao");
        typing().settle();
        EXPECT_EQ(text_.all(), "abcnihao") << one;
        EXPECT_FALSE(typing().has_unfinished());
    }
}

TEST_F(InputMethodTest, ADropGoesWhereItWasShown) {
    text_.load("abcdef");
    text_.select({1, 1});
    show("XY");
    EXPECT_TRUE(vermilion::ui::own_view_drag(view_).put_down(5, "!", false));
    EXPECT_EQ(text_.all(), "aXYbcde!f");
}

} // namespace
