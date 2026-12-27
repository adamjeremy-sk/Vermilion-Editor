// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the spelling word lists: their text, their rules of case, their file and an added word.

#include <gtest/gtest.h>

#include <glib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "core/spell_word_list.h"

namespace {

namespace fs = std::filesystem;

using vermilion::add_to_word_list;
using vermilion::is_list_word;
using vermilion::kWordListLimit;
using vermilion::read_word_list;
using vermilion::WordList;

using Words = std::vector<std::string>;

TEST(SpellWordList, AListWordIsUtf8WithoutBlanksOrControls) {
    EXPECT_TRUE(is_list_word("colour"));
    EXPECT_TRUE(is_list_word("na\u00efve"));
    EXPECT_TRUE(is_list_word("don't"));
    EXPECT_TRUE(is_list_word(std::string(100, 'a')));
    EXPECT_FALSE(is_list_word(std::string(101, 'a')));
    EXPECT_FALSE(is_list_word(""));
    EXPECT_FALSE(is_list_word("two words"));
    EXPECT_FALSE(is_list_word("tab\there"));
    EXPECT_FALSE(is_list_word("no\u00a0break"));
    EXPECT_FALSE(is_list_word("bell\a"));
    EXPECT_FALSE(is_list_word("bad\xff"));
}

TEST(SpellWordList, ParseSortsAndKeepsEachWordOnce) {
    const WordList list = WordList::parse("zebra\napple\nzebra\nMango\n");
    EXPECT_EQ(list.words(), (Words{"Mango", "apple", "zebra"}));
    EXPECT_EQ(list.text(), std::string("Mango\napple\nzebra\n"));
}

TEST(SpellWordList, ParseLeavesOutWhatIsNotAWord) {
    const WordList list = WordList::parse("\xEF\xBB\xBF"
                                          "first\r\n  second\t\n\n\nbad\xff\ntwo words\nlast");
    EXPECT_EQ(list.words(), (Words{"first", "last", "second"}));
    EXPECT_TRUE(WordList::parse("").empty());
    EXPECT_TRUE(WordList::parse("\n\r\n \n").empty());
}

TEST(SpellWordList, CaseFollowsEnchantsPersonalList) {
    const WordList list = WordList::parse("hello\nVermilion\nNASA\niPhone\n\u00e9t\u00e9\n");
    EXPECT_TRUE(list.accepts("hello"));
    EXPECT_TRUE(list.accepts("Hello"));
    EXPECT_TRUE(list.accepts("HELLO"));
    EXPECT_FALSE(list.accepts("hELLO"));
    EXPECT_FALSE(list.accepts("HeLLo"));
    EXPECT_TRUE(list.accepts("Vermilion"));
    EXPECT_TRUE(list.accepts("VERMILION"));
    EXPECT_FALSE(list.accepts("vermilion"));
    EXPECT_TRUE(list.accepts("NASA"));
    EXPECT_FALSE(list.accepts("Nasa"));
    EXPECT_FALSE(list.accepts("nasa"));
    EXPECT_TRUE(list.accepts("iPhone"));
    EXPECT_FALSE(list.accepts("IPhone"));
    EXPECT_TRUE(list.accepts("\u00c9t\u00e9"));
    EXPECT_TRUE(list.accepts("\u00c9T\u00c9"));
    EXPECT_FALSE(list.accepts(""));
    EXPECT_FALSE(list.accepts("HELLO\xff"));
    EXPECT_TRUE(list.contains("hello"));
    EXPECT_FALSE(list.contains("Hello"));
}

TEST(SpellWordList, AddPutsAWordInItsPlaceOnce) {
    WordList list = WordList::parse("banana\ncherry\n");
    EXPECT_TRUE(list.add("apple"));
    EXPECT_TRUE(list.add("blueberry"));
    EXPECT_TRUE(list.add("date"));
    EXPECT_FALSE(list.add("banana"));
    EXPECT_FALSE(list.add("two words"));
    EXPECT_FALSE(list.add(""));
    EXPECT_EQ(list.words(), (Words{"apple", "banana", "blueberry", "cherry", "date"}));
}

TEST(SpellWordList, MergeKeepsEachWordOnce) {
    WordList list = WordList::parse("b\nd\n");
    list.merge(WordList::parse("a\nb\nc\n"));
    EXPECT_EQ(list.words(), (Words{"a", "b", "c", "d"}));
}

class SpellWordListFile : public ::testing::Test {
protected:
    void SetUp() override {
        g_autofree char* made = g_dir_make_tmp("vermilion-words-XXXXXX", nullptr);
        ASSERT_NE(made, nullptr);
        root_ = made;
        path_ = root_ + "/vermilion/words.txt";
    }

    void TearDown() override {
        std::error_code ec;
        fs::remove_all(root_, ec);
    }

    static void put(const std::string& path, const std::string& content) {
        std::error_code ec;
        fs::create_directories(fs::path(path).parent_path(), ec);
        std::ofstream out(path, std::ios::binary);
        out << content;
    }

    static std::string text(const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        std::ostringstream all;
        all << in.rdbuf();
        return all.str();
    }

    // A list of different words, sorted, as large as fits within kWordListLimit.
    static std::string full_list() {
        std::string full;
        char word[16];
        for (int n = 0; full.size() + 11 <= kWordListLimit; ++n) {
            g_snprintf(word, sizeof word, "w%09d\n", n);
            full += word;
        }
        return full;
    }

    std::string root_;
    std::string path_;
};

TEST_F(SpellWordListFile, NoFileIsAnEmptyList) {
    const auto list = read_word_list(path_);
    ASSERT_TRUE(list.is_ok());
    EXPECT_TRUE(list.value().empty());
}

TEST_F(SpellWordListFile, TheFileIsReadAsAList) {
    put(path_, "Vermilion\nGtkSourceView\nbad\xff\n");
    const auto list = read_word_list(path_);
    ASSERT_TRUE(list.is_ok());
    EXPECT_EQ(list.value().words(), (Words{"GtkSourceView", "Vermilion"}));
}

TEST_F(SpellWordListFile, AListAtTheLimitIsReadAndOneByteMoreIsRefused) {
    const std::string full = full_list() + std::string(kWordListLimit - full_list().size(), 'x');
    put(path_, full);
    EXPECT_TRUE(read_word_list(path_).is_ok());
    put(path_, full + "y");
    const auto refused = read_word_list(path_);
    ASSERT_FALSE(refused.is_ok());
    EXPECT_EQ(refused.error().message,
              "Could not read " + path_ + ": the word list is larger than 1 MB");
}

TEST_F(SpellWordListFile, AFifoOrAFolderIsRefusedWithoutWaiting) {
    fs::create_directories(root_ + "/vermilion");
    ASSERT_EQ(mkfifo(path_.c_str(), 0600), 0);
    const auto fifo = read_word_list(path_);
    ASSERT_FALSE(fifo.is_ok());
    EXPECT_EQ(fifo.error().message, "Could not read " + path_ + ": Not a regular file");
    const auto folder = read_word_list(root_);
    ASSERT_FALSE(folder.is_ok());
    EXPECT_EQ(folder.error().message, "Could not read " + root_ + ": Is a directory");
}

TEST_F(SpellWordListFile, AListThatCannotBeReadIsNotWritten) {
    fs::create_directories(root_ + "/vermilion");
    ASSERT_EQ(mkfifo(path_.c_str(), 0600), 0);
    const auto refused = add_to_word_list(path_, "word");
    ASSERT_FALSE(refused.is_ok());
    EXPECT_EQ(refused.error().message, "Could not add word to " + path_ + ": Not a regular file");
    EXPECT_FALSE(fs::is_regular_file(path_));
}

TEST_F(SpellWordListFile, AddMakesTheFolderAndTheFile) {
    ASSERT_TRUE(add_to_word_list(path_, "Vermilion").is_ok());
    ASSERT_TRUE(add_to_word_list(path_, "Enchant").is_ok());
    EXPECT_EQ(text(path_), "Vermilion\nEnchant\n");
}

TEST_F(SpellWordListFile, AddKeepsWhatAnotherProgramWrote) {
    ASSERT_TRUE(add_to_word_list(path_, "mango").is_ok());
    put(path_, "mango\nzebra\n"); // the other program's add, after this one read the list
    ASSERT_TRUE(add_to_word_list(path_, "apple").is_ok());
    EXPECT_EQ(text(path_), "mango\nzebra\napple\n");
}

TEST_F(SpellWordListFile, AWordTheListHoldsWritesNothing) {
    put(path_, "b\na\n");
    ASSERT_TRUE(add_to_word_list(path_, "a").is_ok());
    EXPECT_EQ(text(path_), "b\na\n");
}

// RESILIENCE-2: every line that was no single word went when a word was added.
TEST_F(SpellWordListFile, AddLeavesEveryOtherLineAsItIs) {
    const std::string own = "zebra\n# names of the team:\nAnna Berg\n\n  mango";
    put(path_, own);
    ASSERT_TRUE(add_to_word_list(path_, "apple").is_ok());
    EXPECT_EQ(text(path_), own + "\napple\n");
    put(path_, "\xEF\xBB\xBFone\r\ntwo\r\n");
    ASSERT_TRUE(add_to_word_list(path_, "three").is_ok());
    EXPECT_EQ(text(path_), "\xEF\xBB\xBFone\r\ntwo\r\nthree\r\n");
}

TEST_F(SpellWordListFile, AListInAnotherEncodingIsLeftAsItIs) {
    for (const std::string& own :
         {std::string("M\xFCller\nmango\n"), std::string("\xFF\xFEm\0a\0\n\0", 8)}) {
        put(path_, own);
        const auto refused = add_to_word_list(path_, "apple");
        ASSERT_FALSE(refused.is_ok());
        EXPECT_EQ(refused.error().message,
                  "Could not add apple to " + path_ + ": the word list is not UTF-8 text");
        EXPECT_EQ(text(path_), own);
    }
}

TEST_F(SpellWordListFile, ANonWordIsRefused) {
    const auto refused = add_to_word_list(path_, "two words");
    ASSERT_FALSE(refused.is_ok());
    EXPECT_EQ(refused.error().message, "Could not add two words to " + path_ + ": not a word");
    EXPECT_FALSE(fs::exists(path_));
}

TEST_F(SpellWordListFile, AListThatWouldPassTheLimitIsLeftAsItWas) {
    const std::string full = full_list();
    put(path_, full);
    const auto refused = add_to_word_list(path_, "toolong");
    ASSERT_FALSE(refused.is_ok());
    EXPECT_EQ(refused.error().message,
              "Could not add toolong to " + path_ + ": the word list is larger than 1 MB");
    EXPECT_EQ(text(path_), full);
    put(path_, full + std::string(kWordListLimit, 'x'));
    const auto too_large = add_to_word_list(path_, "word");
    ASSERT_FALSE(too_large.is_ok());
    EXPECT_EQ(too_large.error().message,
              "Could not add word to " + path_ + ": the word list is larger than 1 MB");
}

TEST_F(SpellWordListFile, ALinkIsFollowedAndKept) {
    const std::string target = root_ + "/dotfiles/words.txt";
    put(target, "zebra\n");
    fs::create_directories(root_ + "/vermilion");
    fs::create_symlink(target, path_);
    const auto list = read_word_list(path_);
    ASSERT_TRUE(list.is_ok());
    EXPECT_EQ(list.value().words(), (Words{"zebra"}));
    ASSERT_TRUE(add_to_word_list(path_, "apple").is_ok());
    EXPECT_TRUE(fs::is_symlink(path_));
    EXPECT_EQ(text(target), "zebra\napple\n");
}

TEST_F(SpellWordListFile, ALinkToNothingIsAnEmptyListThatAddFills) {
    const std::string target = root_ + "/dotfiles/words.txt";
    fs::create_directories(root_ + "/dotfiles");
    fs::create_directories(root_ + "/vermilion");
    fs::create_symlink(target, path_);
    const auto list = read_word_list(path_);
    ASSERT_TRUE(list.is_ok());
    EXPECT_TRUE(list.value().empty());
    ASSERT_TRUE(add_to_word_list(path_, "apple").is_ok());
    EXPECT_TRUE(fs::is_symlink(path_));
    EXPECT_EQ(text(target), "apple\n");
}

TEST_F(SpellWordListFile, TheModeIsKept) {
    put(path_, "a\n");
    ASSERT_EQ(chmod(path_.c_str(), 0640), 0);
    ASSERT_TRUE(add_to_word_list(path_, "b").is_ok());
    struct stat info {};
    ASSERT_EQ(stat(path_.c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 0777, 0640u);
}

TEST(SpellWordListPath, ItIsInVermilionsSettingsFolder) {
    g_autofree char* expected = g_build_filename(g_get_user_config_dir(), "vermilion", "words.txt",
                                                 static_cast<char*>(nullptr));
    EXPECT_EQ(vermilion::word_list_path(), std::string(expected));
}

// Another program adds words to the same list at the same time.
TEST_F(SpellWordListFile, TwoWritersAtOnceLoseNoWord) {
    constexpr int kWords = 40;
    const auto letters = [](int i) {
        return std::string(1, static_cast<char>('a' + i / 26)) + static_cast<char>('a' + i % 26);
    };
    const auto write = [&](const std::string& begin) {
        for (int i = 0; i < kWords; ++i) {
            EXPECT_TRUE(vermilion::add_to_word_list(path_, begin + letters(i)));
        }
    };
    std::thread other(write, "one");
    write("two");
    other.join();
    std::ifstream in(path_);
    std::set<std::string> there;
    for (std::string line; std::getline(in, line);) {
        there.insert(line);
    }
    std::string lost;
    for (const char* begin : {"one", "two"}) {
        for (int i = 0; i < kWords; ++i) {
            lost += there.count(begin + letters(i)) == 0 ? begin + letters(i) + " " : "";
        }
    }
    EXPECT_EQ(lost, "");
}

} // namespace
