// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of DocumentLoader, which puts bytes that were read already into a text (F1, F2): what comes
// out, bytes that are no text, the progress and the end. It knows no file, so none can hold it up.

#include "ui/document_loader.h"

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/invalid_text.h"
#include "core/text_format.h"
#include "ui/editor_scheme.h"
#include "ui/gtkx/object_ptr.h"
#include "ui/gtkx/string.h"
#include "ui/text_colours.h"

namespace {

using vermilion::TextEncoding;
using vermilion::ui::DocumentLoader;
using Outcome = DocumentLoader::Outcome;

class DocumentLoaderTest : public ::testing::Test {
protected:
    void start(const std::string& bytes, TextEncoding encoding = TextEncoding::Utf8,
               unsigned progress_ms = DocumentLoader::kProgressMs) {
        start_with(std::make_shared<const std::string>(bytes), encoding, progress_ms);
    }

    void start_with(std::shared_ptr<const std::string> bytes, TextEncoding encoding,
                    unsigned progress_ms) {
        loader_ = std::make_unique<DocumentLoader>(
            buffer_.get(), std::move(bytes), encoding,
            DocumentLoader::Callbacks{[this](int percent) { percents_.push_back(percent); },
                                      [this](Outcome outcome) {
                                          ++finished_;
                                          outcome_ = outcome;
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

    std::string text() const {
        GtkTextIter begin;
        GtkTextIter end;
        gtk_text_buffer_get_bounds(buffer_.get(), &begin, &end);
        return vermilion::gtkx::take_string(
            gtk_text_buffer_get_text(buffer_.get(), &begin, &end, TRUE));
    }

    vermilion::gtkx::ObjectPtr<GtkTextBuffer> buffer_ =
        vermilion::gtkx::ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr));
    std::unique_ptr<DocumentLoader> loader_;
    std::vector<int> percents_;
    int finished_ = 0;
    std::optional<Outcome> outcome_;
};

TEST_F(DocumentLoaderTest, TheTextIsTheBytes) {
    start("what was checked\n");
    EXPECT_EQ(finished_, 0); // never from inside the constructor
    ASSERT_TRUE(wait());
    EXPECT_EQ(outcome_, Outcome::Loaded);
    EXPECT_EQ(text(), "what was checked\n");
    wait(0.05);
    EXPECT_EQ(finished_, 1);
}

TEST_F(DocumentLoaderTest, BytesInAnotherEncodingAreConverted) {
    start("caf\xE9\n", TextEncoding::Latin1);
    ASSERT_TRUE(wait());
    EXPECT_EQ(outcome_, Outcome::Loaded);
    EXPECT_EQ(text(), "caf\xC3\xA9\n");
}

TEST_F(DocumentLoaderTest, InvalidBytesLoadWithEscapesAndTheTextBetweenThemStays) {
    start("a\xFF\xFE"
          "b\n\xE9t\xE9 \xE2\x82");
    ASSERT_TRUE(wait());
    EXPECT_EQ(outcome_, Outcome::LoadedWithInvalidBytes);
    EXPECT_EQ(text(), "a\\FF\\FEb\n\\E9t\\E9 \\E2\\82");
}

TEST_F(DocumentLoaderTest, EscapesAreMarkedAsWrongInEveryScheme) {
    vermilion::ui::TextColours::of(buffer_.get()).set_scheme(vermilion::ui::editor_scheme(false));
    start("ab\xFF"
          "cd");
    ASSERT_TRUE(wait());
    const auto marked = [this] {
        std::string offsets;
        GtkTextIter at;
        gtk_text_buffer_get_start_iter(buffer_.get(), &at);
        while (gtk_text_iter_forward_to_tag_toggle(&at, nullptr) != FALSE) {
            offsets += std::to_string(gtk_text_iter_get_offset(&at)) + " ";
        }
        return offsets;
    };
    EXPECT_EQ(marked(), "2 5 ");
    vermilion::ui::TextColours::of(buffer_.get()).set_scheme(vermilion::ui::editor_scheme(true));
    EXPECT_EQ(marked(), "2 5 ");
}

// A line of nothing but escapes would take seconds to draw.
TEST_F(DocumentLoaderTest, ManyInvalidBytesAreBrokenIntoLines) {
    start(std::string(200, '\xFF'));
    ASSERT_TRUE(wait());
    EXPECT_EQ(gtk_text_buffer_get_line_count(buffer_.get()), 3);
    EXPECT_EQ(gtk_text_buffer_get_char_count(buffer_.get()), 602);
}

// LB-17: half a surrogate pair ended the whole load, and nothing was shown.
// More of them than go in at once: nothing is lost where two pieces meet.
TEST_F(DocumentLoaderTest, AnyNumberOfInvalidBytesComesInPieceByPiece) {
    const std::string bytes(100001, '\xfe');
    start("a" + bytes + "b");
    ASSERT_TRUE(wait());
    EXPECT_EQ(outcome_, Outcome::LoadedWithInvalidBytes);
    EXPECT_EQ(text(), "a" + vermilion::escapes_of(bytes) + "b");
}

TEST_F(DocumentLoaderTest, HalfASurrogatePairLoadsWithEscapes) {
    start(std::string("\xFF\xFE"
                      "a\0\x00\xD8"
                      "b\0\r\0\n\0",
                      12),
          TextEncoding::Utf16Le);
    ASSERT_TRUE(wait());
    EXPECT_EQ(outcome_, Outcome::LoadedWithInvalidBytes);
    EXPECT_EQ(text(), "a\\ED\\A0\\80b\n");
}

// LB-17: so did a byte that Windows-1252 leaves undefined, in a file reopened as Windows-1252.
TEST_F(DocumentLoaderTest, AnUndefinedWindows1252ByteLoadsWithEscapes) {
    start("caf\xE9 \x81 \x93quoted\x94\n", TextEncoding::Windows1252);
    ASSERT_TRUE(wait());
    EXPECT_EQ(outcome_, Outcome::LoadedWithInvalidBytes);
    EXPECT_EQ(text(), "caf\xC3\xA9 \\81 \xE2\x80\x9Cquoted\xE2\x80\x9D\n");
}

TEST_F(DocumentLoaderTest, NoBytesLoadAsAnEmptyText) {
    start_with(nullptr, TextEncoding::Utf8, DocumentLoader::kProgressMs);
    ASSERT_TRUE(wait());
    EXPECT_EQ(outcome_, Outcome::Loaded);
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
    EXPECT_EQ(outcome_, Outcome::Loaded);
    EXPECT_TRUE(text() == line);
}

TEST_F(DocumentLoaderTest, ProgressRisesWithTheTextThatIsIn) {
    std::string big;
    while (big.size() < 32 * 1024 * 1024) {
        big += "a line of plain text to load, and then some more of it\n";
    }
    start(big, TextEncoding::Utf8, 1);
    ASSERT_TRUE(wait(30.0));
    EXPECT_EQ(outcome_, Outcome::Loaded);
    ASSERT_FALSE(percents_.empty());
    for (std::size_t i = 1; i < percents_.size(); ++i) {
        EXPECT_GT(percents_[i], percents_[i - 1]);
    }
    EXPECT_GE(percents_.front(), 0);
    EXPECT_LE(percents_.back(), 100);
    EXPECT_EQ(gtk_text_buffer_get_char_count(buffer_.get()), static_cast<int>(big.size()));
}

TEST_F(DocumentLoaderTest, ADestroyedLoaderCallsNothing) {
    start("text\n", TextEncoding::Utf8, 1);
    loader_.reset();
    EXPECT_FALSE(wait(0.1));
    EXPECT_TRUE(percents_.empty());
    EXPECT_EQ(text(), "");
}

} // namespace
