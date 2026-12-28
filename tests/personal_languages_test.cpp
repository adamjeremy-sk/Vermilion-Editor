// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the language files that do not come with the program: which are taken, what they stand
// before, and that a hostile one costs neither the time nor the memory of the computer.

#include <glib.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "core/language_list.h"
#include "language_test_util.h"

namespace {

using namespace vermilion;

std::string file_of(const std::string& id, const std::string& definitions,
                    const std::string& globs = "*.mine") {
    return "<language id=\"" + id + "\" name=\"My " + id +
           "\" version=\"2.0\" section=\"Others\"><metadata><property name=\"globs\">" + globs +
           "</property></metadata><styles><style id=\"a\" name=\"A\"/></styles><definitions>" +
           definitions + "</definitions></language>";
}

std::string word(const std::string& id, const std::string& pattern) {
    return "<context id=\"" + id + "\"><include><context id=\"w\" style-ref=\"a\"><match>" +
           pattern + "</match></context></include></context>";
}

class PersonalLanguagesTest : public ::testing::Test {
protected:
    PersonalLanguagesTest() {
        for (const std::string& text : test::language_texts()) {
            EXPECT_TRUE(list_.add(text).is_ok());
        }
    }

    // The reason why a file with this text is refused; empty when it is taken.
    std::string refusal(const std::string& text) {
        const std::vector<LanguageRefusal> refused = list_.set_personal({{"x.lang", text}});
        EXPECT_LE(refused.size(), 1u);
        return refused.empty() ? "" : refused.front().reason;
    }

    // The number of parts with a style in `line`, in the language `id`.
    std::size_t parts(const std::string& id, const std::string& line) {
        const auto highlighter = list_.highlighter(id);
        if (highlighter == nullptr) {
            ADD_FAILURE() << id << ": " << list_.read_error();
            return 0;
        }
        LineLooks looks;
        highlighter->read(line, kFirstLine, true, &looks);
        return looks.looks.size();
    }

    LanguageList list_;
};

TEST_F(PersonalLanguagesTest, ANewLanguageIsFoundByItsFileNamesBeforeAllOthers) {
    EXPECT_EQ(refusal(file_of("my", word("my", "zap"), "*.mine;*.c")), "");
    ASSERT_NE(list_.guess("a.mine", ""), nullptr);
    EXPECT_EQ(list_.guess("a.mine", "")->name, "My my");
    EXPECT_EQ(list_.guess("a.c", "text/x-csrc")->id, "my");
    EXPECT_EQ(list_.guess("a.h", "text/x-chdr")->id, "chdr");
    EXPECT_EQ(parts("my", "a zap b zap"), 2u);
    EXPECT_TRUE(list_.set_personal({}).empty());
    EXPECT_EQ(list_.guess("a.mine", ""), nullptr);
    EXPECT_EQ(list_.guess("a.c", "text/x-csrc")->id, "c");
    EXPECT_EQ(list_.highlighter("my"), nullptr);
}

// C++ is made of C; its own files keep the program's C under them.
TEST_F(PersonalLanguagesTest, OneOfTheSameIdStandsBeforeTheProgramsOwn) {
    const std::size_t keyword = parts("cpp", "return");
    EXPECT_EQ(refusal(file_of("c", word("c", "zap"), "*.c")), "");
    EXPECT_EQ(parts("c", "return zap"), 1u);
    EXPECT_EQ(list_.find("c")->name, "My c");
    EXPECT_EQ(parts("cpp", "return"), keyword);
    EXPECT_TRUE(list_.set_personal({}).empty());
    EXPECT_EQ(list_.find("c")->name, "C");
    EXPECT_EQ(parts("c", "return zap"), 1u);
}

TEST_F(PersonalLanguagesTest, ItMayUseTheProgramsLanguagesAndOtherPersonalOnes) {
    const std::string uses = "<context id=\"two\"><include><context ref=\"one:w\"/>"
                             "<context ref=\"def:c-like-comment\"/></include></context>";
    EXPECT_TRUE(
        list_.set_personal({{"1", file_of("one", word("one", "zap"))}, {"2", file_of("two", uses)}})
            .empty());
    EXPECT_EQ(parts("two", "zap // note"), 2u);
    // Without the first, the second is not right either.
    const auto refused = list_.set_personal(
        {{"1", file_of("one", word("one", "(zap"))}, {"2", file_of("two", uses)}});
    EXPECT_EQ(refused.size(), 2u);
    EXPECT_EQ(list_.find("two"), nullptr);
}

// What find() gave stays readable for a text that still has it.
TEST_F(PersonalLanguagesTest, ALanguageThatGoesLeavesAnEmptyOne) {
    ASSERT_EQ(refusal(file_of("my", word("my", "zap"))), "");
    const LanguageInfo* old = list_.find("my");
    const auto highlighter = list_.highlighter("my");
    ASSERT_EQ(refusal(file_of("my", word("my", "zip"))), "");
    EXPECT_NE(list_.find("my"), old);
    EXPECT_EQ(old->id, "my");
    EXPECT_TRUE(old->text.empty());
    LineLooks looks;
    highlighter->read("zap", kFirstLine, true, &looks);
    EXPECT_EQ(looks.looks.size(), 1u);
    EXPECT_EQ(parts("my", "zip"), 1u);
}

TEST_F(PersonalLanguagesTest, WhatIsNoLanguageIsRefused) {
    EXPECT_EQ(refusal("<html/>"), "It is not a language file");
    EXPECT_NE(refusal(""), "");
    EXPECT_NE(refusal("<language id=\"a\""), "");
    EXPECT_EQ(refusal(file_of("my", "") + "\xff"), "It is not a text in UTF-8");
    EXPECT_EQ(refusal(file_of("my", word("my", "zap")) + std::string(1, '\0')),
              "It is not a text in UTF-8");
    EXPECT_EQ(refusal(file_of("my", word("other", "zap"))),
              "It has a mistake: there is no context \"my:my\"");
    EXPECT_NE(refusal(file_of("my", word("my", "\\C"))), "");
    EXPECT_NE(refusal(file_of("my", word("my", "(zap"))), "");
    const std::string right = file_of("my", word("my", "zap"));
    const auto refused = list_.set_personal({{"1.lang", right}, {"2.lang", right}});
    ASSERT_EQ(refused.size(), 1u);
    EXPECT_EQ(refused[0].file, "2.lang");
    EXPECT_EQ(refused[0].reason, "1.lang describes the same language");
    EXPECT_NE(list_.find("my"), nullptr);
}

// Each names the one before twice: 2 to the power of 40.
TEST_F(PersonalLanguagesTest, PatternsThatGrowWithoutEndAreRefused) {
    std::string text = "<define-regex id=\"p0\">aaaaaaaaaa</define-regex>";
    for (int i = 1; i <= 40; ++i) {
        const std::string before = "\\%{p" + std::to_string(i - 1) + "}";
        text += "<define-regex id=\"p" + std::to_string(i) + "\">" + before + before +
                "</define-regex>";
    }
    EXPECT_EQ(refusal(file_of("my", text + word("my", "\\%{p40}"))),
              "It has a mistake: a pattern is too long");
}

TEST_F(PersonalLanguagesTest, WordCharactersThatGrowWithoutEndAreRefused) {
    std::string many;
    for (int i = 0; i < 40000; ++i) {
        many += "\\%[";
    }
    const std::string set =
        "<keyword-char-class>[" + std::string(100000, 'a') + "]</keyword-char-class>";
    EXPECT_EQ(
        refusal(
            file_of("my", word("my", many)).insert(file_of("my", "").find("<definitions>"), set)),
        "It has a mistake: a pattern is too long");
}

TEST_F(PersonalLanguagesTest, ANameHasItsLimit) {
    const std::string name(300, 'n');
    EXPECT_EQ(refusal(file_of(name, word(name, "a"))), "It has a mistake: a name is too long");
    EXPECT_EQ(
        refusal(file_of("my", "<context id=\"my\"><include><context id=\"w\" style-ref=\"" + name +
                                  "\"><match>a</match></context></include></context>")),
        "It has a mistake: a name is too long");
}

// A few kilobytes that PCRE2 needs seconds to compile again and again.
TEST_F(PersonalLanguagesTest, AFileThatTakesTooLongToReadIsRefused) {
    std::string text = "<define-regex id=\"p\">";
    for (int i = 0; i < 60; ++i) { // one with more of them is refused by itself
        text += "(?i)[\\u0100-\\uFFFE]";
    }
    text += "</define-regex><context id=\"my\"><include>";
    for (int i = 0; i < 1000; ++i) { // newer versions of PCRE2 are ten times as fast
        text += "<context><match>\\%{p}" + std::to_string(i) + "</match></context>";
    }
    const gint64 before = g_get_monotonic_time();
    EXPECT_EQ(refusal(file_of("my", text + "</include></context>")),
              "It has a mistake: its patterns take too long to read");
    EXPECT_LT(g_get_monotonic_time() - before, 3 * G_USEC_PER_SEC);
}

// The pattern that finds the next place in a context is made of those of all its children: a list
// that names a long one 300 times, 300 times over, came to gigabytes.
TEST_F(PersonalLanguagesTest, ALongPatternNamedManyTimesFillsNoMemory) {
    std::string text = "<context id=\"long\"><match>a(?#" + std::string(60000, 'x') +
                       ")</match></context><context id=\"list\"><include>";
    for (int i = 0; i < 300; ++i) {
        text += "<context ref=\"long\"/>";
    }
    text += "</include></context><context id=\"my\"><include>";
    for (int i = 0; i < 300; ++i) {
        text += "<context ref=\"list\"/>";
    }
    ASSERT_EQ(refusal(file_of("my", text + "</include></context>")), "");
    const gint64 before = g_get_monotonic_time();
    parts("my", "a b a");
    EXPECT_LT(g_get_monotonic_time() - before, G_USEC_PER_SEC);
}

// 20,000 attempts at one place, each cheap enough by itself.
TEST_F(PersonalLanguagesTest, ManyAttemptsAtOnePlaceStopInTime) {
    std::string text = "<context id=\"l\"><match>(?:a*)*(?:a*)*[cd]</match></context>"
                       "<context id=\"my\"><include>";
    for (int i = 0; i < 9000; ++i) {
        text += "<context ref=\"l\"/>";
    }
    ASSERT_EQ(refusal(file_of("my", text + "</include></context>")), "");
    const gint64 before = g_get_monotonic_time();
    parts("my", std::string(3000, 'a'));
    EXPECT_LT(g_get_monotonic_time() - before, G_USEC_PER_SEC);
}

// The name of an element can turn the direction of what stands behind it.
TEST_F(PersonalLanguagesTest, TheReasonIsFitToBeShown) {
    const std::string reason = refusal("<a><b\u202e x></a>");
    EXPECT_NE(reason, "");
    EXPECT_EQ(reason.find("\u202e"), std::string::npos);
}

TEST_F(PersonalLanguagesTest, ContextsThatGrowWithoutEndAreRefused) {
    const auto lists = [](int count, int times) {
        std::string text = "<context id=\"l0\"><match>a</match></context>";
        for (int i = 1; i <= count; ++i) {
            const std::string id = std::to_string(i - 1);
            text += "<context id=\"l" + std::to_string(i) + "\"><include>";
            for (int k = 0; k < times; ++k) {
                text += "<context ref=\"l" + id + "\"/>";
            }
            text += "</include></context>";
        }
        return text + "<context id=\"my\"><include><context ref=\"l" + std::to_string(count) +
               "\"/></include></context>";
    };
    EXPECT_EQ(refusal(file_of("my", lists(10, 1))), "");
    EXPECT_EQ(refusal(file_of("my", lists(40, 2))), "It has a mistake: it has too many contexts");
    EXPECT_EQ(refusal(file_of("my", lists(3000, 1))),
              "It has a mistake: too many contexts are inside each other");
}

TEST_F(PersonalLanguagesTest, FilesThatLeadToOthersWithoutEndAreRefused) {
    std::vector<LanguageFile> files;
    for (int i = 0; i < 90; ++i) {
        const std::string id = "f" + std::to_string(i);
        const std::string next = "f" + std::to_string(i + 1);
        files.push_back(
            {id, file_of(id, i == 89 ? word(id, "a")
                                     : "<context id=\"" + id + "\"><include><context ref=\"" +
                                           next + ":" + next + "\"/></include></context>")});
    }
    const auto refused = list_.set_personal(files);
    EXPECT_FALSE(refused.empty());
    EXPECT_NE(refused.front().reason.find("too many"), std::string::npos) << refused.front().reason;
}

// A single match that never ends counts as none.
TEST_F(PersonalLanguagesTest, AMatchThatTakesTooMuchWorkIsGivenUp) {
    ASSERT_EQ(refusal(file_of("my", word("my", "(?:a+a+)+$(?=b)[bc]"))), "");
    const gint64 before = g_get_monotonic_time();
    EXPECT_EQ(parts("my", std::string(3000, 'a')), 0u);
    EXPECT_LT(g_get_monotonic_time() - before, 2000000);
}

// Every line costs far more than it may: after a few of them the language stops for good.
TEST_F(PersonalLanguagesTest, ALanguageThatIsAlwaysTooSlowStops) {
    ASSERT_EQ(refusal(file_of("my", word("my", "a(?=[^b]*$)|zap"))), "");
    const auto highlighter = list_.highlighter("my");
    ASSERT_NE(highlighter, nullptr);
    LineLooks looks;
    highlighter->read("zap", kFirstLine, true, &looks);
    EXPECT_EQ(looks.looks.size(), 1u);
    const gint64 before = g_get_monotonic_time();
    const std::string slow(45000, 'a');
    for (int i = 0; i < 1000; ++i) {
        highlighter->read(slow, kFirstLine, false, &looks);
    }
    EXPECT_LT(g_get_monotonic_time() - before, 10000000);
    EXPECT_TRUE(highlighter->stopped());
    highlighter->read("zap", kFirstLine, true, &looks);
    EXPECT_TRUE(looks.looks.empty());
    // Opened anew, it gets another chance.
    ASSERT_EQ(refusal(file_of("my", word("my", "a(?=[^b]*$)|zap"))), "");
    EXPECT_EQ(parts("my", "zap"), 1u);
}

// One step of a pattern may read the whole line, so a very long one is not read at all.
TEST_F(PersonalLanguagesTest, AVeryLongLineHasNoStyles) {
    ASSERT_EQ(refusal(file_of("my", word("my", "zap"))), "");
    EXPECT_EQ(parts("my", "zap" + std::string(40000, ' ')), 1u);
    EXPECT_EQ(parts("my", "zap" + std::string(60000, ' ')), 0u);
}

// A number too large for any group, in what an end takes from its start.
TEST_F(PersonalLanguagesTest, AGroupThatCannotBeThereIsEmpty) {
    const std::string body =
        "<context id=\"my\"><include><context id=\"q\" style-ref=\"a\"><start>(q)</start>"
        "<end>\\%{99999999999999999999@start}e</end></context></include></context>";
    ASSERT_EQ(refusal(file_of("my", body)), "");
    EXPECT_EQ(parts("my", "x q x e x"), 1u);
}

} // namespace
