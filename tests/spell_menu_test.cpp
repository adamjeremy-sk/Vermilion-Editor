// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the right-click menu's spelling entries on a real view (they skip without a display):
// what it holds on a misspelt word and elsewhere, and what its actions do.

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "own_text_util.h"
#include "spell_test_util.h"
#include "ui/spell_commands.h"
#include "ui/spell_menu.h"

namespace {

using spell_test::SpellDisplayTest;
using vermilion::SpellOptions;
using vermilion::test::set_all;
using vermilion::ui::SpellMenu;

using Lines = std::vector<std::string>;

// The entries of `model` as lines "label -> action(target)", sections one after the other and a
// submenu's entries after "label >" with two spaces before them.
void flatten(GMenuModel* model, const std::string& indent, Lines& lines) {
    for (int i = 0; i < g_menu_model_get_n_items(model); ++i) {
        GMenuModel* section = g_menu_model_get_item_link(model, i, G_MENU_LINK_SECTION);
        if (section != nullptr) {
            flatten(section, indent, lines);
            g_object_unref(section);
            continue;
        }
        gchar* label = nullptr;
        gchar* action = nullptr;
        g_menu_model_get_item_attribute(model, i, G_MENU_ATTRIBUTE_LABEL, "s", &label);
        GMenuModel* submenu = g_menu_model_get_item_link(model, i, G_MENU_LINK_SUBMENU);
        if (submenu != nullptr) {
            lines.push_back(indent + label + " >");
            flatten(submenu, indent + "  ", lines);
            g_object_unref(submenu);
            g_free(label);
            continue;
        }
        g_menu_model_get_item_attribute(model, i, G_MENU_ATTRIBUTE_ACTION, "s", &action);
        GVariant* target = g_menu_model_get_item_attribute_value(model, i, G_MENU_ATTRIBUTE_TARGET,
                                                                 G_VARIANT_TYPE_STRING);
        std::string line = indent + label + " -> " + (action != nullptr ? action : "");
        if (target != nullptr) {
            line += "(" + std::string(g_variant_get_string(target, nullptr)) + ")";
            g_variant_unref(target);
        }
        lines.push_back(line);
        g_free(label);
        g_free(action);
    }
}

class SpellMenuTest : public SpellDisplayTest {
protected:
    void TearDown() override {
        menu_.reset();
        SpellDisplayTest::TearDown();
    }

    // The view with `text` (plain), checked to the end, and its menu.
    void open(const std::string& text) {
        show(text, nullptr);
        ASSERT_TRUE(settle());
        menu_ = std::make_unique<SpellMenu>(view_, *adapter_, *checker_,
                                            [this](const std::string& line) { said_ = line; });
    }

    // The menu prepared for character `offset`, flattened.
    Lines at(int offset) {
        menu_->prepare(offset);
        Lines lines;
        flatten(menu_->model(), "", lines);
        return lines;
    }

    // The Language submenu as the menu shows it: Default, then every dictionary installed (this
    // machine's: hunspell-en-us's en_US and any other it has), each label's underscores doubled.
    Lines language_lines() {
        Lines lines{"Language >", "  Default -> spell.language()"};
        for (const std::string& tag : checker_->languages()) {
            std::string label;
            for (char c : tag) {
                label += c == '_' ? "__" : std::string(1, c);
            }
            lines.push_back("  " + label + " -> spell.language(" + tag + ")");
        }
        return lines;
    }

    // Runs the action `name` of the view's group "spell", with a string target or none.
    void run(const char* name, const char* target = nullptr) {
        gtk_widget_activate_action(view_, (std::string("spell.") + name).c_str(),
                                   target != nullptr ? "s" : nullptr, target);
    }

    std::string all_text() const { return text().all(); }

    // The view's own gesture for the secondary button.
    GtkEventController* view_click() const {
        GtkEventController* found = nullptr;
        GListModel* all = gtk_widget_observe_controllers(view_);
        for (guint i = 0; i < g_list_model_get_n_items(all); ++i) {
            auto* one = GTK_EVENT_CONTROLLER(g_list_model_get_item(all, i));
            if (GTK_IS_GESTURE_CLICK(one) && one != menu_->click_controller() &&
                gtk_gesture_single_get_button(GTK_GESTURE_SINGLE(one)) == GDK_BUTTON_SECONDARY) {
                found = one;
            }
            g_object_unref(one); // the view holds it
        }
        g_object_unref(all);
        return found;
    }

    std::unique_ptr<SpellMenu> menu_;
    std::string said_;
};

TEST_F(SpellMenuTest, OnAMisspeltWordTheCorrectionsTheAddsIgnoreAllAndTheLanguage) {
    open("Hello wrold\n");
    const Lines lines = at(7);
    ASSERT_GE(lines.size(), 7u);
    EXPECT_EQ(lines[0], "world -> spell.correct(world)");
    const auto has = [&lines](const std::string& line) {
        return std::find(lines.begin(), lines.end(), line) != lines.end();
    };
    EXPECT_TRUE(has("Add to Vermilion's Dictionary -> spell.add-vermilion"));
    EXPECT_TRUE(has("Add to Personal Dictionary -> spell.add-personal"));
    EXPECT_TRUE(has("Ignore All -> spell.ignore-all"));
    EXPECT_TRUE(has("Language >"));
    EXPECT_TRUE(has("  Default -> spell.language()"));
    EXPECT_TRUE(has("  en__US -> spell.language(en_US)"));
    std::size_t corrections = 0;
    for (const std::string& line : lines) {
        corrections += line.find("spell.correct(") != std::string::npos ? 1 : 0;
    }
    EXPECT_LE(corrections, 5u);
}

TEST_F(SpellMenuTest, ElsewhereOnlyTheLanguageAndWithCheckingOffItIsGrey) {
    open("Hello wrold\n");
    const Lines languages = language_lines();
    EXPECT_NE(std::find(languages.begin(), languages.end(), "  en__US -> spell.language(en_US)"),
              languages.end());
    EXPECT_EQ(at(1), languages);
    // GUI-11 of 0.9.1: a submenu that went and came again left GTK a page of freed entries.
    adapter_->set_checking(false);
    EXPECT_EQ(at(7), languages);
    EXPECT_FALSE(g_action_group_get_action_enabled(menu_->actions(), "language"));
    adapter_->set_checking(true);
    ASSERT_TRUE(settle());
    EXPECT_EQ(at(1), languages);
    EXPECT_TRUE(g_action_group_get_action_enabled(menu_->actions(), "language"));
}

TEST_F(SpellMenuTest, TheAddEntriesFollowTheTickBoxesAndTheProject) {
    open("Hello wrold\n");
    SpellOptions options = checker_->options();
    options.personal_words = false;
    checker_->set_options(options);
    ASSERT_TRUE(settle());
    Lines lines = at(7);
    EXPECT_EQ(
        std::find(lines.begin(), lines.end(), "Add to Personal Dictionary -> spell.add-personal"),
        lines.end());
    options.vermilion_words = false;
    checker_->set_options(options);
    ASSERT_TRUE(settle());
    lines = at(7);
    EXPECT_EQ(std::find(lines.begin(), lines.end(),
                        "Add to Vermilion's Dictionary -> spell.add-vermilion"),
              lines.end());
    options.vermilion_words = true;
    checker_->set_options(options);
    checker_->set_project_words(vermilion::WordList(),
                                [](const std::string&) { return vermilion::ok_status(); });
    ASSERT_TRUE(settle());
    lines = at(7);
    EXPECT_NE(
        std::find(lines.begin(), lines.end(), "Add to Project Dictionary -> spell.add-vermilion"),
        lines.end());
}

TEST_F(SpellMenuTest, ACorrectionReplacesTheWordAsOneEdit) {
    open("Hello wrold here\n");
    at(8);
    run("correct", "world");
    EXPECT_EQ(all_text(), "Hello world here\n");
    gtk_widget_activate_action(view_, "text.undo", nullptr);
    EXPECT_EQ(all_text(), "Hello wrold here\n");
}

// Another program writes the file while the menu is open: the correction took the place of the
// whole new text.
TEST_F(SpellMenuTest, ACorrectionAfterALoadChangesNothing) {
    open("Hello wrold here\n");
    at(8);
    set_all(text(), "");
    set_all(text(), "All of it is new\n");
    run("correct", "world");
    EXPECT_EQ(all_text(), "All of it is new\n");
}

TEST_F(SpellMenuTest, AddToVermilionsDictionaryWritesTheListAndTakesTheMarksAway) {
    open("zyxquill and Zyxquill\n");
    EXPECT_EQ(marked(), (std::vector<std::string>{"zyxquill", "Zyxquill"}));
    at(15);
    run("add-vermilion");
    EXPECT_EQ(marked(), std::vector<std::string>{"zyxquill"});
    std::ifstream in(root_ + "/vermilion/words.txt");
    std::ostringstream list;
    list << in.rdbuf();
    EXPECT_EQ(list.str(), "Zyxquill\n");
}

TEST_F(SpellMenuTest, AFailedAddIsSaidOnTheStatusBar) {
    std::filesystem::create_directories(root_ + "/vermilion/words.txt"); // a folder in its place
    open("Hello wrold\n");
    at(7);
    run("add-vermilion");
    EXPECT_EQ(said_.rfind("Could not add wrold to ", 0), 0u);
    EXPECT_EQ(marked(), std::vector<std::string>{"wrold"});
}

TEST_F(SpellMenuTest, AddToPersonalAndIgnoreAllTakeTheMarksAway) {
    open("Zyxquill wrold\n");
    at(2);
    run("add-personal");
    EXPECT_EQ(marked(), std::vector<std::string>{"wrold"});
    at(10);
    run("ignore-all");
    EXPECT_EQ(marked(), std::vector<std::string>{});
}

TEST_F(SpellMenuTest, TheLanguageEntryIsTheDocumentsOwn) {
    open("Hello wrold\n");
    at(1);
    run("language", "en_US");
    EXPECT_EQ(adapter_->own_language(), "en_US");
    GActionGroup* group = menu_->actions(); // borrowed
    GVariant* state = g_action_group_get_action_state(group, "language");
    ASSERT_NE(state, nullptr);
    EXPECT_STREQ(g_variant_get_string(state, nullptr), "en_US");
    g_variant_unref(state);
    at(1); // a new right-click shows the document's own language again
    state = g_action_group_get_action_state(group, "language");
    EXPECT_STREQ(g_variant_get_string(state, nullptr), "en_US");
    g_variant_unref(state);
    run("language", "");
    EXPECT_EQ(adapter_->own_language(), "");
}

TEST_F(SpellMenuTest, ARightClickMovesTheCursorThereAndFillsTheMenu) {
    open("Hello wrold\n");
    const GdkRectangle place = vermilion::ui::own_view_rectangle_of(view_, 8);
    const double x = place.x + 1;
    const double y = place.y + place.height / 2.0;
    const auto press = [this, x, y] { // the menu's own look at it, and then the view's
        g_signal_emit_by_name(menu_->click_controller(), "pressed", 1, x, y);
        g_signal_emit_by_name(view_click(), "pressed", 1, x, y);
    };
    press();
    int cursor = text().selection().cursor;
    EXPECT_EQ(cursor, 8);
    Lines lines;
    flatten(menu_->model(), "", lines);
    ASSERT_FALSE(lines.empty());
    EXPECT_EQ(lines[0], "world -> spell.correct(world)");
    // Inside the selection the cursor stays where it is.
    text().select({6, 11});
    press();
    cursor = text().selection().cursor;
    EXPECT_EQ(cursor, 11);
}

TEST_F(SpellMenuTest, TheMenuKeyFillsTheMenuForTheCursor) {
    open("Hello wrold\n");
    int at = 7;
    text().select({at, at});
    gboolean handled = TRUE;
    g_signal_emit_by_name(menu_->key_controller(), "key-pressed", GDK_KEY_Menu, 0U,
                          static_cast<GdkModifierType>(0), &handled);
    EXPECT_FALSE(handled); // the view opens its menu as usual
    Lines lines;
    flatten(menu_->model(), "", lines);
    ASSERT_FALSE(lines.empty());
    EXPECT_EQ(lines[0], "world -> spell.correct(world)");
    at = 1;
    text().select({at, at});
    g_signal_emit_by_name(menu_->key_controller(), "key-pressed", GDK_KEY_F10, 0U, GDK_SHIFT_MASK,
                          &handled);
    lines.clear();
    flatten(menu_->model(), "", lines);
    ASSERT_FALSE(lines.empty());
    EXPECT_EQ(lines[0], "Language >");
    // F10 without Shift is the menu bar's, not the right-click menu's.
    at = 7;
    text().select({at, at});
    g_signal_emit_by_name(menu_->key_controller(), "key-pressed", GDK_KEY_F10, 0U,
                          static_cast<GdkModifierType>(0), &handled);
    lines.clear();
    flatten(menu_->model(), "", lines);
    EXPECT_EQ(lines[0], "Language >");
}

TEST_F(SpellMenuTest, AWordWithoutCorrectionsSaysSo) {
    open("Hello qxzqxzqxzqxzqxz\n");
    const Lines lines = at(8);
    ASSERT_FALSE(lines.empty());
    EXPECT_EQ(lines[0], "No corrections -> spell.none");
}

TEST_F(SpellMenuTest, TheNextMisspeltWordIsSelectedWithTheCursorAtItsFarEnd) {
    open("one wrold two teh three\n");
    int start = 0;
    text().select({start, start});
    const auto selected = [this] {
        const vermilion::TextSelection now = text().selection();
        return text().piece(now.start(), now.end()) + "@" + std::to_string(now.cursor);
    };
    GtkWidget* view = view_;
    ASSERT_TRUE(vermilion::ui::select_misspelt(view, *adapter_, true));
    EXPECT_EQ(selected(), "wrold@9");
    ASSERT_TRUE(vermilion::ui::select_misspelt(view, *adapter_, true));
    EXPECT_EQ(selected(), "teh@17");
    ASSERT_TRUE(vermilion::ui::select_misspelt(view, *adapter_, false));
    EXPECT_EQ(selected(), "wrold@4");
    checker_->ignore_all("wrold");
    checker_->ignore_all("teh");
    EXPECT_FALSE(vermilion::ui::select_misspelt(view, *adapter_, true));
    EXPECT_EQ(selected(), "wrold@4"); // nothing changed
}

// The first GtkStack below `widget`, or nullptr: a menu's window has its pages there.
GtkStack* stack_in(GtkWidget* widget) {
    if (GTK_IS_STACK(widget)) {
        return GTK_STACK(widget);
    }
    for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
         child = gtk_widget_get_next_sibling(child)) {
        if (GtkStack* found = stack_in(child)) {
            return found;
        }
    }
    return nullptr;
}

guint pages_of(GtkStack* stack) {
    GtkSelectionModel* pages = gtk_stack_get_pages(stack); // full reference
    const guint count = g_list_model_get_n_items(G_LIST_MODEL(pages));
    g_object_unref(pages);
    return count;
}

// GTK builds the menu's window once and follows the model. A submenu taken out and put in again
// left its old page there with every right-click.
TEST_F(SpellMenuTest, ManyRightClicksLeaveOneLanguagePage) {
    open("a wrod and good words");
    at(3);
    GtkWidget* window = gtk_popover_menu_new_from_model(menu_->model()); // floating
    gtk_widget_set_parent(window, view_);
    GtkStack* stack = stack_in(window);
    ASSERT_NE(stack, nullptr);
    EXPECT_EQ(pages_of(stack), 2u); // the menu and Language
    const Lines on_word = at(3);
    const Lines beside = at(10);
    for (int i = 0; i < 6; ++i) {
        EXPECT_EQ(at(3), on_word);
        EXPECT_EQ(at(10), beside);
    }
    EXPECT_EQ(beside, language_lines());
    EXPECT_EQ(pages_of(stack), 2u);
    gtk_widget_unparent(window);
}

// While the document is saved, replaced in or merged its view cannot be edited; the menu that was
// open already does not get around that.
TEST_F(SpellMenuTest, NoCorrectionIntoATextThatCannotBeEdited) {
    open("a wrod");
    at(3);
    vermilion::ui::own_view_set_editable(view_, false);
    run("correct", "word");
    EXPECT_EQ(all_text(), "a wrod");
    vermilion::ui::own_view_set_editable(view_, true);
    run("correct", "word");
    EXPECT_EQ(all_text(), "a word");
}

} // namespace
