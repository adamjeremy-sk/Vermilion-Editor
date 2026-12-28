// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the layout of a whole text: compared with every line laid out anew after any edits.

#include "text/text_layout.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "made_up_measure.h"

namespace {

using vermilion::LineLayout;
using vermilion::LineLengths;
using vermilion::LineRoom;
using vermilion::MeasuredLine;
using vermilion::OwnText;
using vermilion::TextLayout;

MeasuredLine measure(std::string_view text, int) {
    return vermilion::test::measured(text);
}

std::vector<std::string> lines_of(const std::string& text) {
    std::vector<std::string> lines(1);
    for (const char c : text) {
        if (c == '\n') {
            lines.emplace_back();
        } else {
            lines.back() += c;
        }
    }
    return lines;
}

TEST(TextLayoutTest, AnyEditsLeaveWhatANewLayoutGives) {
    const std::string signs = "abcde ABC\n\n\t";
    for (unsigned seed = 0; seed < 150; ++seed) {
        std::mt19937 random(seed);
        const auto upto = [&random](int most) {
            return static_cast<int>(random() % static_cast<unsigned>(most + 1));
        };
        const auto some = [&](int most) {
            std::string text(static_cast<std::size_t>(upto(most)), ' ');
            for (char& c : text) {
                c = signs[static_cast<std::size_t>(upto(static_cast<int>(signs.size()) - 1))];
            }
            return text;
        };
        OwnText text;
        text.load(some(2000));
        LineRoom room{static_cast<double>(50 + upto(200)), 40, upto(3) != 0};
        TextLayout layout(text, room, measure);
        for (int step = 0; step < 40; ++step) {
            SCOPED_TRACE("seed " + std::to_string(seed) + ", step " + std::to_string(step));
            const auto edit = [&] {
                const int from = upto(text.characters());
                const int most = std::min(text.characters() - from, upto(5) == 0 ? 500 : 20);
                text.replace(from, from + upto(most), some(upto(5) == 0 ? 300 : 10));
            };
            switch (upto(7)) {
            case 0:
                text.undo();
                break;
            case 1:
                text.redo();
                break;
            case 2: {
                text.begin_step();
                for (int i = upto(6); i > 0; --i) {
                    edit();
                    if (upto(3) == 0) { // asked in the middle of a step
                        ASSERT_EQ(layout.lines(), text.state().lines());
                    }
                }
                text.end_step();
                break;
            }
            case 3:
                room.width = 50 + upto(200);
                layout.set_room(room);
                break;
            default:
                edit();
            }
            const std::vector<std::string> lines = lines_of(text.all());
            ASSERT_EQ(layout.lines(), static_cast<int>(lines.size()));
            // Some lines in any order, and now and then all of them.
            for (int i = 0; i < 5; ++i) {
                const int line = upto(layout.lines() - 1);
                const LineLayout fresh(measure(lines[static_cast<std::size_t>(line)], line), room);
                const auto ours = layout.line(line);
                ASSERT_EQ(ours->characters(), fresh.characters());
                ASSERT_EQ(ours->rows(), fresh.rows());
                ASSERT_EQ(ours->right(0), fresh.right(0));
            }
            if (upto(4) != 0) {
                continue;
            }
            std::vector<TextLayout::Row> rows;
            std::size_t longest = 0;
            for (int line = 0; line < layout.lines(); ++line) {
                longest = std::max(longest, lines[static_cast<std::size_t>(line)].size());
                for (int row = 0; row < layout.line(line)->rows(); ++row) {
                    rows.push_back({line, row});
                }
            }
            ASSERT_EQ(layout.rows(), static_cast<std::int64_t>(rows.size()));
            ASSERT_GE(layout.widest(), static_cast<double>(longest) * 10);
            const int last = static_cast<int>(rows.size()) - 1;
            for (int i = 0; i < 10; ++i) {
                const int from = upto(last);
                const int by = upto(80) - 40;
                const TextLayout::Row here = rows[static_cast<std::size_t>(from)];
                const TextLayout::Row there =
                    rows[static_cast<std::size_t>(std::clamp(from + by, 0, last))];
                const TextLayout::Row moved = layout.moved(here, by);
                ASSERT_EQ(moved.line, there.line);
                ASSERT_EQ(moved.row, there.row);
                const TextLayout::Row at = layout.at(from);
                ASSERT_EQ(at.line, here.line);
                ASSERT_EQ(at.row, here.row);
                // A place is found again by where it stands, when its cursor stands alone there.
                const int place = upto(text.characters());
                const TextLayout::Row row = layout.row_of(place);
                const int found = layout.place_at(row, layout.x_of(place));
                ASSERT_EQ(layout.row_of(found).row, row.row);
                ASSERT_EQ(layout.x_of(found), layout.x_of(place));
            }
        }
    }
}

TEST(TextLayoutTest, FoldedLinesHaveNoRow) {
    OwnText text;
    text.load("one\ntwo\nthree\nfour\nfive");
    TextLayout layout(text, LineRoom{30, 40, true}, measure);
    layout.hide(1, 3);
    layout.line(2); // to be asked about it does not show it
    EXPECT_TRUE(layout.hidden(2));
    const TextLayout::Row next = layout.moved({0, 0}, 1);
    EXPECT_EQ(next.line, 3);
    EXPECT_EQ(layout.moved(next, -1).line, 0);
    layout.set_room(LineRoom{20, 40, true});
    EXPECT_TRUE(layout.hidden(1));
    EXPECT_EQ(layout.rows_above(3), 2);
    // Lines around them come and go.
    text.replace(0, 0, "zero\n");
    EXPECT_FALSE(layout.hidden(1));
    EXPECT_TRUE(layout.hidden(2));
    EXPECT_TRUE(layout.hidden(3));
    // An edit within shows its line.
    text.replace(text.line_start(3), text.line_start(3), "x");
    EXPECT_TRUE(layout.hidden(2));
    EXPECT_FALSE(layout.hidden(3));
    layout.show(0, layout.lines());
    EXPECT_FALSE(layout.hidden(2));
    EXPECT_EQ(layout.line(2)->rows(), 2);
    // Even when nothing is left to be seen there is an answer.
    layout.hide(0, layout.lines());
    EXPECT_EQ(layout.rows(), 0);
    EXPECT_EQ(layout.moved({0, 0}, 5).line, 0);
    EXPECT_LT(layout.at(7).line, layout.lines());
}

TEST(TextLayoutTest, LinesAreMeasuredWhenTheyAreAskedForAndOnce) {
    OwnText text;
    std::string lines;
    for (int i = 0; i < 1000; ++i) {
        lines += "abc def ghi\n";
    }
    text.load(lines);
    std::vector<int> asked;
    TextLayout layout(text, LineRoom{70, 40, true}, [&asked](std::string_view line, int number) {
        asked.push_back(number);
        return measure(line, number);
    });
    asked.clear();
    // 11 letters in rows of 7.
    EXPECT_EQ(layout.rows(), 2001);
    layout.moved({500, 0}, 10);
    layout.moved({500, 0}, 10);
    EXPECT_EQ(asked, (std::vector<int>{500, 501, 502, 503, 504, 505}));
    asked.clear();
    // An edit asks for its own line again, whatever number the others have now.
    text.replace(text.line_start(502), text.line_start(502), "a\nb");
    layout.moved({500, 0}, 12);
    EXPECT_EQ(asked, (std::vector<int>{502, 503}));
    asked.clear();
    layout.measure_again(501, 503);
    layout.moved({500, 0}, 12);
    EXPECT_EQ(asked, (std::vector<int>{501, 502}));
}

// It is measured once and out of view then; its letters are wider than the guess.
TEST(TextLayoutTest, TheWidestLineStaysKnownWhenItIsKeptNoLonger) {
    OwnText text;
    std::string lines = "abc\n" + std::string(20, 'w');
    for (int i = 0; i < 2000; ++i) {
        lines += "\nabc";
    }
    text.load(lines);
    TextLayout layout(text, LineRoom{100, 40, false}, [](std::string_view line, int number) {
        MeasuredLine out = measure(line, number);
        for (vermilion::Letter& letter : out.letters) {
            letter.width *= line.size() == 20 ? 5 : 1;
        }
        return out;
    });
    layout.line(1);
    EXPECT_EQ(layout.widest(), 1000);
    layout.moved({2, 0}, 1500); // the lines that are kept are others now
    EXPECT_EQ(layout.widest(), 1000);
    layout.set_room(LineRoom{120, 40, false});
    EXPECT_EQ(layout.widest(), 1000);
    text.replace(0, 0, "x\n"); // it is another line now
    EXPECT_EQ(layout.widest(), 1000);
    text.replace(6, 26, "");
    EXPECT_LT(layout.widest(), 1000);
}

TEST(TextLayoutTest, AFoldOfAMillionLinesIsPassedOverAtOnce) {
    OwnText text;
    text.load(std::string(1000000, '\n'));
    TextLayout layout(text, LineRoom{100, 40, false}, measure);
    layout.hide(10, 999990);
    const auto begin = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000; ++i) {
        ASSERT_EQ(layout.moved({9, 0}, 1).line, 999990);
        ASSERT_EQ(layout.moved({999990, 0}, -1).line, 9);
    }
    const std::chrono::duration<double, std::milli> time = std::chrono::steady_clock::now() - begin;
    EXPECT_LT(time.count(), 1000); // line by line it takes 7 seconds
}

TEST(TextLayoutTest, TheLongestLineIsKnownThroughEdits) {
    LineLengths lengths;
    EXPECT_EQ(lengths.longest(), 0);
    for (const int length : {5, 3000, 1023, 1024, 3000, 7}) {
        lengths.add(length);
    }
    for (const int longest : {3000, 3000, 1024, 1023, 7, 5}) {
        EXPECT_EQ(lengths.longest(), longest);
        lengths.remove(longest);
    }
    EXPECT_EQ(lengths.longest(), 0);
}

// Letters that are not finished make room in their line; the places are the text's own all the
// same.
TEST(TextLayoutTest, UnfinishedLettersMakeRoomAndAreNotInTheText) {
    const std::string start = "one two three\nfour five six seven\neight";
    for (unsigned seed = 0; seed < 200; ++seed) {
        std::mt19937 random(seed);
        const auto upto = [&random](int most) {
            return static_cast<int>(random() % static_cast<unsigned>(most + 1));
        };
        const LineRoom room{static_cast<double>(60 + upto(120)), 40, upto(3) != 0};
        OwnText text;
        text.load(start);
        TextLayout layout(text, room, measure);
        layout.moved({0, 0}, upto(6));
        const int at = upto(text.characters());
        const std::string letters(static_cast<std::size_t>(1 + upto(12)), 'x');
        const auto count = static_cast<int>(letters.size());
        layout.set_unfinished(at, letters);
        ASSERT_EQ(layout.unfinished().characters, count);
        std::string with = start;
        with.insert(static_cast<std::size_t>(at), letters);
        OwnText whole;
        whole.load(with);
        TextLayout as(whole, room, measure);
        for (int place = 0; place <= text.characters(); ++place) {
            const int there = place > at ? place + count : place;
            ASSERT_EQ(layout.row_of(place).line, as.row_of(there).line) << seed;
            ASSERT_EQ(layout.row_of(place).row, as.row_of(there).row) << seed << " " << place;
            ASSERT_EQ(layout.x_of(place), as.x_of(there)) << seed << " " << place;
        }
        for (int in = 0; in <= count; ++in) {
            ASSERT_EQ(layout.spot_in_unfinished(in).row.row, as.row_of(at + in).row);
            ASSERT_EQ(layout.spot_in_unfinished(in).x, as.x_of(at + in));
        }
        for (int line = 0; line < layout.lines(); ++line) {
            for (int row = 0; row < layout.line(line)->rows(); ++row) {
                for (const double x : {0.0, 35.0, 90.0, 500.0}) {
                    const int there = as.place_at({line, row}, x);
                    const int here = there <= at ? there : std::max(at, there - count);
                    ASSERT_EQ(layout.place_at({line, row}, x), here) << seed;
                }
                const int there = whole.line_start(line) + as.line(line)->row_start(row);
                ASSERT_EQ(layout.start_of({line, row}),
                          there <= at ? there : std::max(at, there - count));
            }
        }
        // An edit takes them away, as does nothing in their place.
        if (upto(1) == 0) {
            layout.set_unfinished(0, "");
        } else {
            text.replace(at, at, "y\n");
        }
        EXPECT_EQ(layout.unfinished().characters, 0);
        TextLayout bare(text, room, measure);
        for (int place = 0; place <= text.characters(); ++place) {
            ASSERT_EQ(layout.row_of(place).row, bare.row_of(place).row) << seed;
            ASSERT_EQ(layout.x_of(place), bare.x_of(place)) << seed;
        }
    }
}

TEST(TextLayoutTest, AMillionLinesAreQuick) {
    std::string lines;
    while (lines.size() < 20000000) {
        lines += "a line of text\n    and another one, which is longer than it is\n\n";
    }
    OwnText text;
    text.load(lines);
    const auto since = [](std::chrono::steady_clock::time_point begin) {
        return static_cast<int>(std::chrono::duration_cast<std::chrono::microseconds>(
                                    std::chrono::steady_clock::now() - begin)
                                    .count());
    };
    auto begin = std::chrono::steady_clock::now();
    TextLayout layout(text, LineRoom{300, 40, true}, measure);
    const int whole = since(begin);
    begin = std::chrono::steady_clock::now();
    layout.set_room(LineRoom{310, 40, true});
    const int room = since(begin);
    const int middle = layout.lines() / 2;
    begin = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000; ++i) {
        text.type("a\n");
        text.select({text.line_start(middle + i), text.line_start(middle + i)});
        layout.moved({middle + i, 0}, 60);
        layout.rows();
    }
    const int letters = since(begin) / 1000;
    RecordProperty("whole_us", whole);
    RecordProperty("room_us", room);
    RecordProperty("letter_us", letters);
    EXPECT_LT(whole, 2000000);
    EXPECT_LT(room, 2000000);
    EXPECT_LT(letters, 5000);
}

} // namespace
