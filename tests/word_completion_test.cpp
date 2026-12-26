// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the words that finish the one being typed: which documents give them, and when they are
// collected again.

#include <gtest/gtest.h>
#include <gtksourceview/gtksource.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "ui/gtkx/object_ptr.h"
#include "ui/word_completion.h"

namespace {

using vermilion::gtkx::ObjectPtr;
using vermilion::ui::WordCompletion;
using Words = std::vector<std::string>;

class WordCompletionTest : public ::testing::Test {
protected:
    struct Text {
        ObjectPtr<GtkTextBuffer> buffer;
        std::uint64_t edits = 0;
    };

    std::map<std::uint64_t, Text> texts_;
    WordCompletion completion_{[this] {
        std::vector<WordCompletion::Source> sources;
        for (const auto& [id, text] : texts_) {
            sources.push_back({id, text.edits, text.buffer.get()});
        }
        return sources;
    }};

    void put(std::uint64_t id, const std::string& text) {
        Text& one = texts_[id];
        if (!one.buffer) {
            one.buffer = ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr));
        }
        gtk_text_buffer_set_text(one.buffer.get(), text.c_str(), static_cast<int>(text.size()));
        ++one.edits;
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

// GtkSourceView waits for every answer that it has asked for.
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
    put(1, "call(my_v\u00e4lue");
    GtkTextBuffer* buffer = texts_[1].buffer.get();
    GtkTextIter start;
    GtkTextIter cursor;
    EXPECT_EQ(WordCompletion::begun_word(buffer, &start, &cursor), "my_v\u00e4lue");
    EXPECT_EQ(gtk_text_iter_get_offset(&start), 5);
    gtk_text_buffer_get_iter_at_offset(buffer, &cursor, 7);
    gtk_text_buffer_place_cursor(buffer, &cursor);
    EXPECT_EQ(WordCompletion::begun_word(buffer, &start, &cursor), "my");
    gtk_text_buffer_get_iter_at_offset(buffer, &cursor, 5);
    gtk_text_buffer_place_cursor(buffer, &cursor);
    EXPECT_EQ(WordCompletion::begun_word(buffer, &start, &cursor), "");
}

} // namespace
