// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the code view on a real display (they skip without one): its keys, its line numbers, the
// colours of a very long line, and the list of words.

#include "ui/code_view.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "gtkx/object_ptr.h"
#include "gtkx/signal.h"
#include "marked_text.h"
#include "ui/editor_scheme.h"
#include "ui/kept_by_gtk.h"
#include "ui/languages.h"
#include "ui/text_colours.h"
#include "ui/word_completion.h"
#include "ui/word_list.h"

namespace {

using namespace vermilion::ui;
using vermilion::gtkx::ObjectPtr;

constexpr auto kCtrlShift = static_cast<GdkModifierType>(GDK_CONTROL_MASK | GDK_SHIFT_MASK);
constexpr auto kNoKeys = static_cast<GdkModifierType>(0);

class CodeViewTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!gtk_init_check()) {
            GTEST_SKIP() << "no display";
        }
        // A cursor that blinks never lets the main loop rest.
        g_object_set(gtk_settings_get_default(), "gtk-cursor-blink", FALSE, nullptr);
        window_ = GTK_WINDOW(gtk_window_new());
        view_ = GTK_WIDGET(g_object_new(vermilion_code_view_get_type(), nullptr));
        GtkWidget* scrolled = gtk_scrolled_window_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), view_);
        gtk_window_set_child(window_, scrolled);
        gtk_window_set_default_size(window_, 500, 400);
        code().set_scheme(editor_scheme(false));
        code().set_tab_width(4);
        gtk_window_present(window_);
        rest();
    }

    void TearDown() override {
        if (window_ != nullptr) {
            gtk_window_destroy(window_);
            rest();
        }
    }

    static void rest() {
        for (int quiet = 0; quiet < 30;) {
            quiet = g_main_context_iteration(nullptr, FALSE) != FALSE ? 0 : quiet + 1;
            g_usleep(500);
        }
    }

    CodeView& code() const { return CodeView::of(view_); }
    GtkTextBuffer* buffer() const { return gtk_text_view_get_buffer(GTK_TEXT_VIEW(view_)); }
    void put(const std::string& marked) const { vermilion::test::put_marked(buffer(), marked); }
    std::string text() const { return vermilion::test::marked_text(buffer()); }

    // Whether anything of the view took the key: its controllers first, then the bindings of its
    // class, of which the first one counts, as in GTK.
    bool press(guint key, GdkModifierType state = kNoKeys) const {
        const auto controllers =
            ObjectPtr<GListModel>::adopt(gtk_widget_observe_controllers(view_));
        const guint count = g_list_model_get_n_items(controllers.get());
        for (guint i = 0; i < count; ++i) {
            const auto one =
                ObjectPtr<GObject>::adopt(G_OBJECT(g_list_model_get_item(controllers.get(), i)));
            if (GTK_IS_EVENT_CONTROLLER_KEY(one.get())) {
                gboolean taken = FALSE;
                g_signal_emit_by_name(one.get(), "key-pressed", key, 0U, state, &taken);
                if (taken != FALSE) {
                    return true;
                }
            }
        }
        for (guint i = 0; i < count; ++i) {
            const auto one =
                ObjectPtr<GObject>::adopt(G_OBJECT(g_list_model_get_item(controllers.get(), i)));
            if (GTK_IS_SHORTCUT_CONTROLLER(one.get()) && run_binding(one.get(), key, state)) {
                return true;
            }
        }
        return false;
    }

    bool run_binding(GObject* controller, guint key, GdkModifierType state) const {
        GListModel* shortcuts = G_LIST_MODEL(controller);
        for (guint i = 0; i < g_list_model_get_n_items(shortcuts); ++i) {
            const auto one =
                ObjectPtr<GtkShortcut>::adopt(GTK_SHORTCUT(g_list_model_get_item(shortcuts, i)));
            GtkShortcutTrigger* trigger = gtk_shortcut_get_trigger(one.get()); // borrowed
            if (GTK_IS_KEYVAL_TRIGGER(trigger) &&
                gtk_keyval_trigger_get_keyval(GTK_KEYVAL_TRIGGER(trigger)) == key &&
                gtk_keyval_trigger_get_modifiers(GTK_KEYVAL_TRIGGER(trigger)) == state) {
                return gtk_shortcut_action_activate(gtk_shortcut_get_action(one.get()),
                                                    GTK_SHORTCUT_ACTION_EXCLUSIVE, view_,
                                                    gtk_shortcut_get_arguments(one.get())) != FALSE;
            }
        }
        return false;
    }

    GtkWindow* window_ = nullptr;
    GtkWidget* view_ = nullptr;
};

// GTK tells the desktop of a selection at every edit, and each time asks the X server something:
// that made Shift+Tab, and its Undo, take half a minute with many lines. Every program of a display
// shares one primary selection, and a test beside this one may take it: then it is tried again.
TEST_F(CodeViewTest, AStepOfManyEditsTellsOfItsSelectionOnce) {
    GdkClipboard* primary = gtk_widget_get_primary_clipboard(view_);
    int claimed = 0; // the clipboard says "changed" each time that it is told
    const auto changed = vermilion::gtkx::connect<void(GdkClipboard*)>(
        primary, "changed", [&claimed](GdkClipboard*) { ++claimed; });
    const auto step = [&](bool back) {
        claimed = 0;
        const bool taken = back ? press(GDK_KEY_ISO_Left_Tab, GDK_SHIFT_MASK) : press(GDK_KEY_Tab);
        rest(); // on X11 a selection is lost a little later
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_selection_bounds(buffer(), &start, &end);
        return taken && claimed <= 3 &&
               gtk_text_iter_get_line(&end) - gtk_text_iter_get_line(&start) == 300 &&
               gdk_clipboard_is_local(primary) != FALSE &&
               text().substr(0, 6) == (back ? "^line\n" : "^\tline") &&
               gtk_text_buffer_get_char_count(buffer()) == (back ? 1500 : 1800); // every line
    };
    // Tab and Shift+Tab each on its own: the fewer steps, the sooner nobody comes between them.
    for (const bool back : {false, true}) {
        std::string from;
        for (int i = 0; i < 300; ++i) {
            from += back ? "\tline\n" : "line\n";
        }
        bool well = false;
        for (int i = 0; i < 100 && !well; ++i) {
            g_usleep(static_cast<gulong>(g_random_int_range(0, 1 + 1000 * i)));
            put("^" + from + "|");
            well = step(back);
        }
        EXPECT_TRUE(well) << back;
    }
}

// GTK would draw the line anew for every one of its parts. A test beside this one may take the
// selection of the display; what is asked is asked again then.
TEST_F(CodeViewTest, ASelectionInALineOfManyColoursIsAVeil) {
    std::string line;
    for (int i = 0; i < 400; ++i) {
        line += i % 2 == 0 ? "ab" : "cd";
    }
    put("one\n|" + line + "\nlast");
    GtkTextTag* tag = gtk_text_buffer_create_tag(buffer(), nullptr, "weight", 700, nullptr);
    const auto at = [this](int row, int offset) {
        GtkTextIter place;
        gtk_text_buffer_get_iter_at_line_offset(buffer(), &place, row, offset);
        return place;
    };
    for (int i = 0; i < 400; i += 2) {
        const GtkTextIter from = at(1, 2 * i);
        const GtkTextIter to = at(1, 2 * i + 2);
        gtk_text_buffer_apply_tag(buffer(), tag, &from, &to);
    }
    // The cursor goes from one place to the other with Shift held: only its mark moves.
    const auto veiled = [&](const GtkTextIter& from, const GtkTextIter& to) {
        for (int i = 0; i < 20; ++i) {
            gtk_text_buffer_place_cursor(buffer(), &from);
            rest();
            EXPECT_FALSE(gtk_widget_has_css_class(view_, "vm-many-parts"));
            gtk_text_buffer_move_mark(buffer(), gtk_text_buffer_get_insert(buffer()), &to);
            rest();
            if (gtk_text_buffer_get_has_selection(buffer()) != FALSE) {
                break;
            }
        }
        return gtk_widget_has_css_class(view_, "vm-many-parts") != FALSE;
    };
    EXPECT_TRUE(veiled(at(1, 5), at(2, 3)));
    EXPECT_FALSE(veiled(at(0, 0), at(2, 3))); // the line is whole inside: GTK draws it once
    EXPECT_TRUE(veiled(at(0, 0), at(1, 300)));
    EXPECT_FALSE(veiled(at(0, 0), at(0, 2)));
}

TEST_F(CodeViewTest, TabAndReturnFollowTheSettings) {
    put("  a|b");
    EXPECT_TRUE(press(GDK_KEY_Tab));
    EXPECT_EQ(text(), "  a\t|b");
    code().set_types_spaces(true);
    put("  a|b");
    EXPECT_TRUE(press(GDK_KEY_Tab));
    EXPECT_EQ(text(), "  a |b");
    EXPECT_TRUE(press(GDK_KEY_ISO_Left_Tab, GDK_SHIFT_MASK));
    EXPECT_EQ(text(), "a |b");
    put("  a|");
    EXPECT_TRUE(press(GDK_KEY_Return)); // GTK's own
    EXPECT_EQ(text(), "  a\n|");
    code().set_auto_indent(true);
    put("  a|");
    EXPECT_TRUE(press(GDK_KEY_Return));
    EXPECT_EQ(text(), "  a\n  |");
    EXPECT_TRUE(press(GDK_KEY_Return, GDK_SHIFT_MASK));
    EXPECT_EQ(text(), "  a\n  \n|");
}

TEST_F(CodeViewTest, TheKeysOfTheEditingCommands) {
    put("one\ntwo|");
    EXPECT_TRUE(press(GDK_KEY_Up, GDK_ALT_MASK));
    EXPECT_EQ(text(), "|two\n^one");
    put("|(a)");
    EXPECT_TRUE(press(GDK_KEY_percent, GDK_CONTROL_MASK));
    EXPECT_EQ(text(), "(a|)");
    put("n = 9|");
    EXPECT_TRUE(press(GDK_KEY_x, kCtrlShift));
    EXPECT_EQ(text(), "n = 8|");
    bool opened = false;
    code().set_completion([&opened] { opened = true; });
    EXPECT_TRUE(press(GDK_KEY_space, GDK_CONTROL_MASK));
    EXPECT_TRUE(opened);
}

TEST_F(CodeViewTest, ATextThatIsOnlyForReadingStaysAsItIs) {
    gtk_text_view_set_editable(GTK_TEXT_VIEW(view_), FALSE);
    code().set_auto_indent(true);
    const std::string kept = "one\n  two 9|\nthree";
    put(kept);
    press(GDK_KEY_Tab);
    press(GDK_KEY_ISO_Left_Tab, GDK_SHIFT_MASK);
    press(GDK_KEY_Return);
    press(GDK_KEY_BackSpace, GDK_CONTROL_MASK);
    press(GDK_KEY_Up, GDK_ALT_MASK);
    press(GDK_KEY_Left, GDK_ALT_MASK);
    press(GDK_KEY_x, kCtrlShift);
    EXPECT_EQ(text(), kept);
}

TEST_F(CodeViewTest, TheNumbersMakeRoomForTheLastLine) {
    EXPECT_EQ(code().gutter(), nullptr);
    code().set_line_numbers(true);
    rest();
    ASSERT_NE(code().gutter(), nullptr);
    const int narrow = gtk_widget_get_width(code().gutter());
    EXPECT_GT(narrow, 0);
    put(std::string(12000, '\n') + "|");
    rest();
    EXPECT_GT(gtk_widget_get_width(code().gutter()), narrow);
    put("one\ntwo\nthree|");
    rest();
    EXPECT_EQ(gtk_widget_get_width(code().gutter()), narrow);
    code().set_line_numbers(false);
    rest();
    EXPECT_EQ(code().gutter(), nullptr);
}

// A click puts the cursor at the start of the line; a double click selects it.
TEST_F(CodeViewTest, AClickOnANumberGoesToItsLine) {
    put("one\ntwo\n|three");
    code().set_line_numbers(true);
    rest();
    GdkRectangle second;
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_line(buffer(), &at, 1);
    gtk_text_view_get_iter_location(GTK_TEXT_VIEW(view_), &at, &second);
    int y = 0;
    gtk_text_view_buffer_to_window_coords(GTK_TEXT_VIEW(view_), GTK_TEXT_WINDOW_LEFT, 0,
                                          second.y + second.height / 2, nullptr, &y);
    const double x = gtk_widget_get_width(code().gutter()) / 2.0;
    EXPECT_TRUE(text_gutter_press(code().gutter(), x, y, 1, kNoKeys));
    EXPECT_EQ(text(), "one\n|two\nthree");
    EXPECT_TRUE(text_gutter_press(code().gutter(), x, y, 2, kNoKeys));
    EXPECT_NE(text().find('^'), std::string::npos);
}

// The colours of its first part, and no freeze: 45,000 parts took GTK more than a minute.
TEST_F(CodeViewTest, AnEnormousLineOpensAtOnce) {
    std::string line;
    for (int i = 0; i < 9000; ++i) {
        line += "function a(b){return b+1};";
    }
    TextColours::of(buffer()).set_scheme(editor_scheme(false));
    TextColours::of(buffer()).set_language(languages().find("js"));
    gtk_text_buffer_set_text(buffer(), line.c_str(), static_cast<int>(line.size()));
    const gint64 before = g_get_monotonic_time();
    TextColours::of(buffer()).finish(0, 0);
    EXPECT_LT(g_get_monotonic_time() - before, 5 * G_USEC_PER_SEC);
    const auto coloured = [this](int offset) {
        GtkTextIter at;
        gtk_text_buffer_get_iter_at_offset(buffer(), &at, offset);
        GSList* tags = gtk_text_iter_get_tags(&at); // the list is ours
        const bool any = tags != nullptr;
        g_slist_free(tags);
        return any;
    };
    EXPECT_TRUE(coloured(0));
    EXPECT_TRUE(coloured(26 * 100));
    EXPECT_FALSE(coloured(26 * 8000));
    gtk_text_buffer_set_text(buffer(), "", 0); // before GTK lays it out
}

// The panes of Compare: no cursor is shown, and only the view turns the pages.
TEST_F(CodeViewTest, PagesTurnWithoutACursor) {
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(view_), FALSE);
    put("|" + std::string(2000, '\n'));
    rest();
    GtkAdjustment* down = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view_)); // borrowed
    const auto until = [](const std::function<bool()>& done) {
        const gint64 end = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
        while (!done() && g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
        }
    };
    until([down] { return gtk_adjustment_get_upper(down) > 10000; }); // it is measured
    double before = gtk_adjustment_get_value(down);
    for (int i = 0; i < 4; ++i) {
        g_signal_emit_by_name(view_, "move-cursor", GTK_MOVEMENT_PAGES, 1, FALSE);
        until([&] { return gtk_adjustment_get_value(down) > before + 100; });
        rest();
        EXPECT_GT(gtk_adjustment_get_value(down), before + 100) << i;
        before = gtk_adjustment_get_value(down);
    }
}

// The colours of a place far down take many turns of the main loop: the window is drawn between.
TEST_F(CodeViewTest, TheWindowIsDrawnWhileAFarPlaceIsRead) {
    std::string text;
    for (int i = 0; i < 60000; ++i) {
        text += "const f = async (a, {b, c}) => { return `x ${a + `y ${b}`}`; };\n";
    }
    TextColours& colours = TextColours::of(buffer());
    colours.set_scheme(editor_scheme(false));
    gtk_text_buffer_set_text(buffer(), text.c_str(), static_cast<int>(text.size()));
    colours.set_language(languages().find("js"));
    colours.show(59990, 59999);
    int turns = 0;
    const guint drawing = g_idle_add_full(
        GDK_PRIORITY_REDRAW,
        [](gpointer data) -> gboolean {
            ++*static_cast<int*>(data);
            return G_SOURCE_CONTINUE;
        },
        &turns, nullptr);
    // Most of the text is still to be read by then, however slow the machine is.
    for (int i = 0; i < 60 && turns <= 5; ++i) {
        g_main_context_iteration(nullptr, FALSE);
    }
    g_source_remove(drawing);
    EXPECT_GT(turns, 5);
    gtk_text_buffer_set_text(buffer(), "", 0);
}

// Nothing is measured yet right after the text changed, and every line seems to be in view: only so
// many are coloured as find room. A folded line gets no colours before it is unfolded.
TEST_F(CodeViewTest, OnlyWhatFindsRoomIsColoured) {
    std::string text;
    for (int i = 0; i < 20000; ++i) {
        text += "int a; // note\n";
    }
    TextColours& colours = TextColours::of(buffer());
    colours.set_scheme(editor_scheme(false));
    colours.set_language(languages().find("c"));
    gtk_text_buffer_set_text(buffer(), text.c_str(), static_cast<int>(text.size()));
    GtkTextIter at;
    gtk_text_buffer_get_start_iter(buffer(), &at);
    gtk_text_buffer_place_cursor(buffer(), &at);
    GtkTextTag* fold =
        gtk_text_buffer_create_tag(buffer(), nullptr, "invisible", TRUE, nullptr); // the table's
    GtkTextIter end;
    gtk_text_buffer_get_iter_at_line(buffer(), &at, 5);
    gtk_text_buffer_get_iter_at_line(buffer(), &end, 10000);
    gtk_text_buffer_apply_tag(buffer(), fold, &at, &end);
    rest();
    const auto coloured = [this](int line) {
        GtkTextIter place;
        gtk_text_buffer_get_iter_at_line(buffer(), &place, line);
        GSList* tags = gtk_text_iter_get_tags(&place); // the list is ours
        const guint count = g_slist_length(tags);
        g_slist_free(tags);
        return count;
    };
    EXPECT_EQ(coloured(4), 1u);
    EXPECT_EQ(coloured(10001), 1u); // right below the fold
    int all = 0;
    for (int line = 0; line < 20000; ++line) {
        all += coloured(line) != (line >= 5 && line < 10000 ? 1u : 0u) ? 1 : 0;
    }
    EXPECT_LT(all, 200);
    gtk_text_buffer_remove_tag(buffer(), fold, &at, &end);
    gtk_text_buffer_get_iter_at_line(buffer(), &at, 5);
    gtk_text_buffer_get_iter_at_line(buffer(), &end, 10000);
    gtk_text_buffer_remove_tag(buffer(), fold, &at, &end);
    rest();
    EXPECT_EQ(coloured(6), 1u);
}

class SuggestionsTest : public CodeViewTest {
protected:
    // Whether the view shows a list.
    bool list_is_open() const {
        for (GtkWidget* child = gtk_widget_get_first_child(view_); child != nullptr;
             child = gtk_widget_get_next_sibling(child)) {
            if (GTK_IS_POPOVER(child) && gtk_widget_get_visible(child) != FALSE) {
                return true;
            }
        }
        return false;
    }

    void type(const char* letter) const { gtk_text_buffer_insert_at_cursor(buffer(), letter, -1); }

    std::uint64_t edits_ = 0;
    WordCompletion completion_{
        [this] { return std::vector<WordCompletion::Source>{{1, ++edits_, buffer()}}; }};
};

TEST_F(SuggestionsTest, TheListOpensOnlyWhereTheFocusIs) {
    completion_.add_to(view_);
    completion_.set_while_typing(true);
    put("result r|");
    gtk_widget_grab_focus(view_);
    rest();
    if (gtk_widget_has_focus(view_) == FALSE) {
        GTEST_SKIP() << "the window has no focus here";
    }
    type("e");
    rest();
    EXPECT_TRUE(list_is_open());
    put("result r|");
    rest();
    EXPECT_FALSE(list_is_open());
    gtk_window_set_focus(window_, nullptr); // as while Replace writes into the text
    type("e");
    rest();
    EXPECT_FALSE(list_is_open());
}

// A tab closed while the words are collected: nobody is left to be told of them.
TEST_F(SuggestionsTest, TheViewMayGoWhileTheWordsAreCollected) {
    completion_.add_to(view_);
    completion_.set_while_typing(true);
    std::string text;
    for (int i = 0; i < 200000; ++i) {
        text += "word" + std::to_string(i) + " ";
    }
    put(text + "|");
    press(GDK_KEY_space, GDK_CONTROL_MASK); // nothing: no word stands before the cursor
    put(text + "wo|");
    press(GDK_KEY_space, GDK_CONTROL_MASK);
    const auto kept = ObjectPtr<GtkTextBuffer>::ref(buffer());
    gtk_window_destroy(std::exchange(window_, nullptr));
    const gint64 end = g_get_monotonic_time() + G_USEC_PER_SEC;
    while (g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(500);
    }
}

TEST_F(CodeViewTest, TheListOfWordsTakesOnlyItsOwnKeys) {
    put("re|");
    gtk_widget_grab_focus(view_);
    std::string taken;
    bool gone = false;
    {
        WordList list(
            GTK_TEXT_VIEW(view_), [&taken](const std::string& word) { taken = word; },
            [&gone] { gone = true; });
        GtkTextIter start;
        gtk_text_buffer_get_start_iter(buffer(), &start);
        const std::vector<std::string> words{"read", "rest", "result"};
        list.show(words, 2, start);
        rest();
        ASSERT_TRUE(list.open());
        EXPECT_EQ(list.size(), 3u);
        EXPECT_EQ(list.chosen(), -1);
        EXPECT_FALSE(list.key(GDK_KEY_Return, kNoKeys)); // none is chosen: a new line
        EXPECT_FALSE(list.key(GDK_KEY_x, kNoKeys));
        EXPECT_TRUE(list.key(GDK_KEY_Down, kNoKeys));
        EXPECT_EQ(list.chosen(), 0);
        EXPECT_TRUE(list.key(GDK_KEY_Page_Down, kNoKeys));
        EXPECT_EQ(list.chosen(), 2);
        EXPECT_TRUE(list.key(GDK_KEY_Up, kNoKeys));
        EXPECT_TRUE(list.key(GDK_KEY_Tab, kNoKeys));
        EXPECT_EQ(taken, "rest");
        EXPECT_FALSE(list.open());
        list.show(words, 2, start);
        EXPECT_TRUE(list.key(GDK_KEY_3, GDK_ALT_MASK));
        EXPECT_EQ(taken, "result");
        list.show(words, 2, start);
        EXPECT_FALSE(gone);
        EXPECT_FALSE(list.key(GDK_KEY_Escape, kNoKeys)); // the window hears of it too
        EXPECT_TRUE(gone);
        EXPECT_FALSE(list.key(GDK_KEY_Down, kNoKeys));
        list.show({}, 2, start);
        EXPECT_FALSE(list.open());
    }
    rest();
}

} // namespace
