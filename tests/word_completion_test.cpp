// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the words that finish the one being typed: which documents give them, and when they are
// collected again.

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "diff_pixels.h"
#include "own_text_util.h"
#include "ui/own_view.h"
#include "ui/own_view_input.h"
#include "ui/view_cursor.h"
#include "ui/view_typing.h"
#include "ui/word_completion.h"
#include "ui/word_list.h"

namespace {

using vermilion::OwnText;
using vermilion::test::set_all;
using vermilion::ui::WordCompletion;
using vermilion::ui::WordList;
using Words = std::vector<std::string>;

class WordCompletionTest : public ::testing::Test {
protected:
    std::map<std::uint64_t, std::unique_ptr<OwnText>> texts_;
    WordCompletion completion_{[this] {
        std::vector<WordCompletion::Source> sources;
        for (const auto& [id, text] : texts_) {
            sources.push_back({id, text->state()});
        }
        return sources;
    }};

    void put(std::uint64_t id, const std::string& text) {
        std::unique_ptr<OwnText>& one = texts_[id];
        if (one == nullptr) {
            one = std::make_unique<OwnText>();
        }
        one->load(text);
    }

    Words find(const std::string& begun) {
        bool answered = false;
        Words found;
        completion_.find(begun, [&](Words words) {
            answered = true;
            found = std::move(words);
        });
        const gint64 end = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
        while (!answered && g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
        EXPECT_TRUE(answered);
        return found;
    }
};

TEST_F(WordCompletionTest, EveryOpenDocumentGivesItsWords) {
    put(1, "return result;");
    put(2, "the rest");
    EXPECT_EQ(find("re"), (Words{"rest", "result", "return"}));
    EXPECT_EQ(completion_.narrowed("ret"), (Words{"return"}));
    texts_.erase(1);
    EXPECT_EQ(find("re"), (Words{"rest"}));
    put(2, "remainder");
    EXPECT_EQ(find("re"), (Words{"remainder"}));
}

TEST_F(WordCompletionTest, AVeryLargeDocumentGivesNone) {
    put(1, "return");
    put(2, "rest " + std::string(WordCompletion::kLargest, ' '));
    EXPECT_EQ(find("re"), (Words{"return"}));
}

// Whoever asks waits for an answer to every question.
TEST_F(WordCompletionTest, AQuestionThatIsOvertakenIsAnsweredToo) {
    put(1, "return");
    int answers = 0;
    completion_.find("r", [&answers](const Words& words) {
        ++answers;
        EXPECT_TRUE(words.empty());
    });
    EXPECT_EQ(find("re"), (Words{"return"}));
    EXPECT_EQ(answers, 1);
}

TEST_F(WordCompletionTest, TheBegunWordStandsBeforeTheCursor) {
    put(1, "x\ncall(my_v\u00e4lue");
    OwnText& document = *texts_[1];
    const auto begun = [&document](int cursor) {
        document.select({cursor, cursor});
        int start = 0;
        const std::string word = WordCompletion::begun_word(document, &start);
        return word + "@" + std::to_string(start);
    };
    EXPECT_EQ(begun(15), "my_v\u00e4lue@7");
    EXPECT_EQ(begun(9), "my@7");
    EXPECT_EQ(begun(7), "@7");
    EXPECT_EQ(begun(2), "@2"); // not over the end of a line
}

// The list in a view, on a real display (the tests skip without one).
class SuggestionsTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!gtk_init_check()) {
            GTEST_SKIP() << "no display";
        }
        window_ = GTK_WINDOW(gtk_window_new());
        gtk_window_set_default_size(window_, 500, 400);
        text_ = std::make_shared<OwnText>();
        view_ = vermilion::ui::own_view_new(text_);
        vermilion::ui::own_view_cursor(view_).set_on(true);
        vermilion::ui::own_view_set_editable(view_, true);
        gtk_window_set_child(window_, view_);
        gtk_window_present(window_);
        diff_pixels::wait_drawn(view_);
    }
    void TearDown() override {
        if (window_ != nullptr) {
            gtk_window_destroy(window_);
        }
    }

    void put(const std::string& text) {
        text_->load(text);
        text_->select({text_->characters(), text_->characters()});
    }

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

    void type(const char* letter) const { vermilion::ui::own_view_typing(view_).put_in(letter); }

    GtkWindow* window_ = nullptr;
    GtkWidget* view_ = nullptr;
    std::shared_ptr<OwnText> text_;
    WordCompletion completion_{
        [this] { return std::vector<WordCompletion::Source>{{1, text_->state()}}; }};
};

// The windows of tests that run at the same time take the keyboard away for a moment: then it is
// waited for, and what was typed without it is typed again.
TEST_F(SuggestionsTest, TheListOpensOnlyWhereTheFocusIs) {
    completion_.add_to(view_, *text_);
    completion_.set_while_typing(true);
    const gint64 end = g_get_monotonic_time() + 30 * G_USEC_PER_SEC;
    const auto focused = [this] { return gtk_widget_has_focus(view_) != FALSE; };
    bool open = false;
    while (!open && g_get_monotonic_time() < end) {
        put("result r");
        gtk_widget_grab_focus(view_);
        if (!focused()) {
            gtk_window_present(window_);
            diff_pixels::spin(200);
            continue;
        }
        type("e");
        ASSERT_TRUE(diff_pixels::spin_until([&] { return list_is_open() || !focused(); }));
        open = focused();
        type("s"); // it follows the word
        diff_pixels::spin(100);
        open = open && (list_is_open() || focused());
    }
    if (!open) {
        GTEST_SKIP() << "the window has no focus here";
    }
    EXPECT_TRUE(list_is_open());
    put("result r");
    EXPECT_TRUE(diff_pixels::spin_until([this] { return !list_is_open(); }));
    gtk_window_set_focus(window_, nullptr); // as while Replace writes into the text
    type("e");
    diff_pixels::spin(200);
    EXPECT_FALSE(list_is_open());
}

TEST_F(SuggestionsTest, TheViewMayGoWhileTheWordsAreCollected) {
    completion_.add_to(view_, *text_);
    std::string text;
    for (int i = 0; i < 200000; ++i) {
        text += "word" + std::to_string(i) + " ";
    }
    put(text);
    const auto ask = [this] {
        return vermilion::ui::own_view_key(view_, GDK_KEY_space, GDK_CONTROL_MASK);
    };
    EXPECT_TRUE(ask()); // nothing: no word stands before the cursor
    put(text + "wo");
    EXPECT_TRUE(ask());
    gtk_window_destroy(std::exchange(window_, nullptr));
    diff_pixels::spin(500);
}

TEST_F(SuggestionsTest, TheListOfWordsTakesOnlyItsOwnKeys) {
    constexpr auto kNoKeys = static_cast<GdkModifierType>(0);
    std::string taken;
    bool gone = false;
    WordList list(
        view_, [&taken](const std::string& word) { taken = word; }, [&gone] { gone = true; });
    const GdkRectangle start{10, 0, 1, 17};
    const std::vector<std::string> words{"read", "rest", "result"};
    list.show(words, 2, start);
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

} // namespace
