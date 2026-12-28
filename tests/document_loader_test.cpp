// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the loads of a file's bytes, with a real main loop and worker thread.

#include "flow/document_loader.h"

#include <glib.h>
#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/invalid_text.h"

namespace {

using vermilion::DocumentLoader;
using vermilion::LoadedText;
using vermilion::PlaceRange;
using vermilion::TextEncoding;

class DocumentLoaderTest : public ::testing::Test {
protected:
    void start(const std::string& bytes, TextEncoding encoding = TextEncoding::Utf8,
               unsigned progress_ms = DocumentLoader::kProgressMs) {
        start_with(std::make_shared<const std::string>(bytes), encoding, progress_ms);
    }

    void start_with(std::shared_ptr<const std::string> bytes, TextEncoding encoding,
                    unsigned progress_ms) {
        loader_ = std::make_unique<DocumentLoader>(
            std::move(bytes), encoding,
            DocumentLoader::Callbacks{[this](int percent) { percents_.push_back(percent); },
                                      [this](std::shared_ptr<LoadedText> loaded) {
                                          ++finished_;
                                          loaded_ = std::move(loaded);
                                          loader_.reset(); // it may be destroyed here
                                      }},
            progress_ms);
    }

    // Runs the main loop until the load has ended, for at most `seconds`.
    bool wait(double seconds = 5.0) {
        const gint64 end = g_get_monotonic_time() + static_cast<gint64>(seconds * G_USEC_PER_SEC);
        while (finished_ == 0 && g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
        }
        return finished_ > 0;
    }

    std::string text() const { return loaded_ != nullptr ? loaded_->text.all() : "(none)"; }
    bool all_shown() const { return loaded_->wrong.empty(); }

    std::unique_ptr<DocumentLoader> loader_;
    std::vector<int> percents_;
    int finished_ = 0;
    std::shared_ptr<LoadedText> loaded_;
};

TEST_F(DocumentLoaderTest, TheTextIsTheBytes) {
    start("what was checked\n");
    EXPECT_EQ(finished_, 0); // never from inside the constructor
    ASSERT_TRUE(wait());
    EXPECT_TRUE(all_shown());
    EXPECT_EQ(text(), "what was checked\n");
    wait(0.05);
    EXPECT_EQ(finished_, 1);
}

TEST_F(DocumentLoaderTest, BytesInAnotherEncodingAreConverted) {
    start("caf\xE9\n", TextEncoding::Latin1);
    ASSERT_TRUE(wait());
    EXPECT_TRUE(all_shown());
    EXPECT_EQ(text(), "caf\xC3\xA9\n");
}

TEST_F(DocumentLoaderTest, InvalidBytesLoadWithEscapesAndTheTextBetweenThemStays) {
    start("a\xFF\xFE"
          "b\n\xE9t\xE9 \xE2\x82");
    ASSERT_TRUE(wait());
    EXPECT_FALSE(all_shown());
    EXPECT_EQ(text(), "a\\FF\\FEb\n\\E9t\\E9 \\E2\\82");
}

TEST_F(DocumentLoaderTest, WhereTheEscapesStandIsTold) {
    start("ab\xFF"
          "cd\xC3\xA9\xFE\xFF");
    ASSERT_TRUE(wait());
    EXPECT_EQ(loaded_->wrong, (std::vector<PlaceRange>{{2, 5}, {8, 14}}));
}

// A line of nothing but escapes would take seconds to draw.
TEST_F(DocumentLoaderTest, ManyInvalidBytesAreBrokenIntoLines) {
    start(std::string(200, '\xFF'));
    ASSERT_TRUE(wait());
    EXPECT_EQ(loaded_->text.lines(), 3);
    EXPECT_EQ(loaded_->text.characters(), 602);
}

// LB-17: half a surrogate pair ended the whole load, and nothing was shown.
// More of them than go in at once: nothing is lost where two pieces meet.
TEST_F(DocumentLoaderTest, AnyNumberOfInvalidBytesComesInPieceByPiece) {
    const std::string bytes(100001, '\xfe');
    start("a" + bytes + "b");
    ASSERT_TRUE(wait());
    EXPECT_FALSE(all_shown());
    EXPECT_EQ(text(), "a" + vermilion::escapes_of(bytes) + "b");
}

TEST_F(DocumentLoaderTest, HalfASurrogatePairLoadsWithEscapes) {
    start(std::string("\xFF\xFE"
                      "a\0\x00\xD8"
                      "b\0\r\0\n\0",
                      12),
          TextEncoding::Utf16Le);
    ASSERT_TRUE(wait());
    EXPECT_FALSE(all_shown());
    EXPECT_EQ(text(), "a\\ED\\A0\\80b\n");
}

// LB-17: so did a byte that Windows-1252 leaves undefined, in a file reopened as Windows-1252.
TEST_F(DocumentLoaderTest, AnUndefinedWindows1252ByteLoadsWithEscapes) {
    start("caf\xE9 \x81 \x93quoted\x94\n", TextEncoding::Windows1252);
    ASSERT_TRUE(wait());
    EXPECT_FALSE(all_shown());
    EXPECT_EQ(text(), "caf\xC3\xA9 \\81 \xE2\x80\x9Cquoted\xE2\x80\x9D\n");
}

TEST_F(DocumentLoaderTest, NoBytesLoadAsAnEmptyText) {
    start_with(nullptr, TextEncoding::Utf8, DocumentLoader::kProgressMs);
    ASSERT_TRUE(wait());
    EXPECT_TRUE(all_shown());
    EXPECT_EQ(text(), "");
}

// Slices end between characters, also in a line that is longer than a slice.
TEST_F(DocumentLoaderTest, ALongLineOfWideCharactersComesInWhole) {
    std::string line = "x";
    while (line.size() < 1024 * 1024) {
        line += "\xE2\x82\xAC";
    }
    start(line);
    ASSERT_TRUE(wait());
    EXPECT_TRUE(all_shown());
    EXPECT_TRUE(text() == line);
}

TEST_F(DocumentLoaderTest, ProgressRisesWithTheTextThatIsIn) {
    std::string big;
    while (big.size() < 32 * 1024 * 1024) {
        big += "a line of plain text to load, and then some more of it\n";
    }
    start(big, TextEncoding::Utf8, 1);
    ASSERT_TRUE(wait(30.0));
    EXPECT_TRUE(all_shown());
    for (std::size_t i = 1; i < percents_.size(); ++i) {
        EXPECT_GT(percents_[i], percents_[i - 1]);
    }
    EXPECT_EQ(loaded_->text.characters(), static_cast<int>(big.size()));
}

// A key that waits when a small file begins to load comes into its text, not before it.
TEST_F(DocumentLoaderTest, ASmallFileIsThereBeforeAKeyThatWaits) {
    int finished_at_the_key = -1;
    struct Key {
        int* finished;
        int* seen;
    } key{&finished_, &finished_at_the_key};
    g_idle_add_full(
        G_PRIORITY_DEFAULT, // what GTK's events have
        [](gpointer data) -> gboolean {
            *static_cast<Key*>(data)->seen = *static_cast<Key*>(data)->finished;
            return G_SOURCE_REMOVE;
        },
        &key, nullptr);
    start(std::string(DocumentLoader::kAtOnceBytes, 'a'));
    while (finished_at_the_key < 0) {
        g_main_context_iteration(nullptr, FALSE);
    }
    EXPECT_EQ(finished_at_the_key, 1);
}

TEST_F(DocumentLoaderTest, ADestroyedLoaderCallsNothing) {
    start("text\n", TextEncoding::Utf8, 1);
    loader_.reset();
    EXPECT_FALSE(wait(0.1));
    EXPECT_TRUE(percents_.empty());
    EXPECT_EQ(text(), "(none)");
}

} // namespace
