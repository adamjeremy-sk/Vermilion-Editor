// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the layout of a line, with a measure that is made up: a small letter is 10 wide and goes
// to the right, a capital 10 and to the left, a digit 4, '^' joins the letter before it.

#include "text/line_layout.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace {

using vermilion::Letter;
using vermilion::LineLayout;
using vermilion::LineRoom;
using vermilion::MeasuredLine;

bool capital(char c) {
    return std::isupper(static_cast<unsigned char>(c)) != 0;
}

// Levels: a capital is turned; a digit between capitals goes to the right within them; a blank
// is turned when both its neighbours are.
MeasuredLine measured(const std::string& text, bool right_to_left = false) {
    MeasuredLine out;
    out.characters = static_cast<int>(text.size());
    out.right_to_left = right_to_left;
    const int base = right_to_left ? 1 : 0;
    char strong = right_to_left ? 'A' : 'a';
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '^' && !out.letters.empty()) {
            continue;
        }
        Letter letter;
        letter.at = static_cast<int>(i);
        letter.tab = c == '\t';
        letter.blank = c == ' ' || letter.tab;
        letter.may_wrap = i > 0 && !letter.blank && (text[i - 1] == ' ' || text[i - 1] == '\t');
        letter.width = std::isdigit(static_cast<unsigned char>(c)) != 0 ? 4 : 10;
        const std::size_t next = text.find_first_not_of(" \t", i);
        const bool turned_next = next == std::string::npos ? right_to_left : capital(text[next]);
        if (letter.blank) {
            letter.level = static_cast<unsigned char>(
                capital(strong) == turned_next ? (turned_next ? 1 : base + base % 2) : base);
        } else if (letter.width == 4) {
            letter.level = static_cast<unsigned char>(capital(strong) ? 2 : base + base % 2);
        } else {
            strong = c;
            letter.level = static_cast<unsigned char>(capital(c) ? 1 : base + base % 2);
        }
        out.letters.push_back(letter);
    }
    return out;
}

LineLayout laid(const std::string& text, double width, bool right_to_left = false,
                bool wrap = true) {
    return LineLayout(measured(text, right_to_left), LineRoom{width, 40, wrap});
}

std::vector<int> starts(const LineLayout& line) {
    std::vector<int> out;
    for (int row = 0; row < line.rows(); ++row) {
        out.push_back(line.row_start(row));
    }
    return out;
}

using Places = std::vector<int>;

TEST(LineLayoutTest, AnEmptyLineHasOneRow) {
    const LineLayout line = laid("", 100);
    EXPECT_EQ(line.rows(), 1);
    EXPECT_EQ(line.row_of(0), 0);
    EXPECT_EQ(line.x_of(0), 0);
    EXPECT_EQ(line.place_at(0, 50), 0);
    EXPECT_TRUE(line.stretches(0, 0, 0).empty());
    EXPECT_TRUE(line.pieces(0, 0, 100).empty());
    EXPECT_EQ(laid("", 100, true).x_of(0), 100);
}

TEST(LineLayoutTest, RowsBeginAtWords) {
    EXPECT_EQ(starts(laid("abc def ghi", 70)), (Places{0, 8}));
    EXPECT_EQ(starts(laid("abc def ghi", 69)), (Places{0, 4, 8}));
    // A word that is longer than the row is cut where the row ends.
    EXPECT_EQ(starts(laid("ab cdefghij", 40)), (Places{0, 3, 7}));
    // At least one letter stands in each row, however narrow.
    EXPECT_EQ(starts(laid("abc", 0)), (Places{0, 1, 2}));
    EXPECT_EQ(starts(laid("abc def ghi", 20, false, false)), (Places{0}));
}

TEST(LineLayoutTest, BlanksHangOverTheEdge) {
    const LineLayout line = laid("abcd    efg", 40);
    EXPECT_EQ(starts(line), (Places{0, 8}));
    EXPECT_EQ(line.right(0), 80);
    EXPECT_EQ(line.x_of(7), 70);
    // The place where the row ends is the start of the next one.
    EXPECT_EQ(line.row_of(8), 1);
    EXPECT_EQ(line.x_of(8), 0);
    const LineLayout turned = laid("ABCD    EFG", 40, true);
    EXPECT_EQ(turned.left(0), -40);
    EXPECT_EQ(turned.x_of(0), 40);
    EXPECT_EQ(turned.x_of(4), 0);
}

TEST(LineLayoutTest, TabsGoToTheNextStop) {
    const LineLayout line = laid("a\tb\t\tabcd\te", 1000);
    EXPECT_EQ(line.x_of(2), 40);
    EXPECT_EQ(line.x_of(4), 80);
    EXPECT_EQ(line.x_of(5), 120);
    EXPECT_EQ(line.x_of(10), 200); // from one stop to the next
    // They are counted from the start of their row.
    const LineLayout rows = laid("abcdef g\th", 70);
    EXPECT_EQ(starts(rows), (Places{0, 7}));
    EXPECT_EQ(rows.x_of(9), 40);
    // And from the right in a line that begins there.
    EXPECT_EQ(laid("A\tB", 200, true).x_of(2), 160);
}

TEST(LineLayoutTest, ATabBesideAStopLosesNoWidthToFractions) {
    MeasuredLine line = measured("abc\td");
    for (Letter& letter : line.letters) {
        letter.width = 8.4F;
    }
    const double tab = 3 * 8.4 + 1e-6;
    const LineLayout at(line, LineRoom{1000, tab, true});
    EXPECT_NEAR(at.x_of(4), 2 * tab, 0.001);
}

TEST(LineLayoutTest, TurnedTextStandsInItsOwnOrder) {
    // The eye sees: ab CBA cd
    const LineLayout line = laid("ab ABC cd", 1000);
    EXPECT_EQ(line.x_of(3), 60);
    EXPECT_EQ(line.x_of(4), 50);
    EXPECT_EQ(line.x_of(6), 60);
    const auto covered = line.stretches(0, 1, 4);
    ASSERT_EQ(covered.size(), 2U);
    EXPECT_EQ(covered[0].x, 10);
    EXPECT_EQ(covered[0].width, 20);
    EXPECT_EQ(covered[1].x, 50);
    EXPECT_EQ(covered[1].width, 10);
    EXPECT_EQ(line.stretches(0, 0, 9).size(), 1U);
    const auto pieces = line.pieces(0, 0, 1000);
    ASSERT_EQ(pieces.size(), 3U);
    EXPECT_EQ(pieces[1].from, 3);
    EXPECT_EQ(pieces[1].to, 6);
    EXPECT_EQ(pieces[1].x, 30);
    EXPECT_TRUE(pieces[1].right_to_left);
}

TEST(LineLayoutTest, APlaceWithinALetterIsThatLetters) {
    const LineLayout line = laid("ab^^c", 1000);
    EXPECT_EQ(line.x_of(1), 10);
    EXPECT_EQ(line.x_of(2), 10);
    EXPECT_EQ(line.x_of(3), 10);
    EXPECT_EQ(line.x_of(4), 20);
    EXPECT_EQ(line.x_of(5), 30);
    EXPECT_EQ(line.place_at(0, 18), 4);
    EXPECT_EQ(laid("ab^^", 1000).x_of(4), 20);
}

TEST(LineLayoutTest, OnlyWhatIsInViewIsPaintedCutBetweenWords) {
    const LineLayout line = laid("abc def ghi\tjkl mno", 0, false, false);
    const auto pieces = line.pieces(0, 55, 85);
    ASSERT_EQ(pieces.size(), 1U);
    EXPECT_EQ(pieces[0].from, 4);
    EXPECT_EQ(pieces[0].to, 11);
    EXPECT_EQ(pieces[0].x, 40);
    EXPECT_EQ(line.pieces(0, 0, 1000).size(), 2U);
    EXPECT_TRUE(line.pieces(0, 1000, 2000).empty());
}

// The same said letter by letter, without runs and halves.
struct Plain {
    std::vector<std::size_t> order; // from the left to the right
    std::vector<double> x;          // of each letter's left edge, by letter
    std::vector<double> width;
    std::vector<int> level;
    std::size_t first = 0;
};

Plain plain_row(const MeasuredLine& line, const LineLayout& layout, int row, double tab) {
    Plain out;
    std::vector<std::size_t> in;
    for (std::size_t i = 0; i < line.letters.size(); ++i) {
        if (line.letters[i].at >= layout.row_start(row) &&
            line.letters[i].at < layout.row_end(row)) {
            in.push_back(i);
        }
    }
    out.first = in.empty() ? 0 : in.front();
    double along = 0;
    for (const std::size_t i : in) {
        const Letter& letter = line.letters[i];
        const double end = letter.tab ? (std::floor(along / tab) + 1) * tab : along + letter.width;
        out.width.push_back(end - along);
        along = end;
        bool with_line = true; // up to the row's end or a tab nothing but blanks
        for (std::size_t j = i; j <= in.back() && with_line && !line.letters[j].tab; ++j) {
            with_line = line.letters[j].blank;
        }
        out.level.push_back(with_line ? (line.right_to_left ? 1 : 0) : letter.level);
    }
    out.order.resize(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        out.order[i] = i;
    }
    for (int level = 3; level > 0; --level) {
        for (std::size_t i = 0; i < in.size();) {
            std::size_t end = i;
            while (end < in.size() && out.level[out.order[end]] >= level) {
                ++end;
            }
            std::reverse(out.order.begin() + static_cast<std::ptrdiff_t>(i),
                         out.order.begin() + static_cast<std::ptrdiff_t>(end));
            i = std::max(end, i + 1);
        }
    }
    out.x.resize(in.size());
    double x = layout.left(row);
    for (const std::size_t i : out.order) {
        out.x[i] = x;
        x += out.width[i];
    }
    return out;
}

TEST(LineLayoutTest, AnyLineStandsAsLetterByLetter) {
    const std::string signs = "abcdeABCDE12   \t^";
    for (unsigned seed = 0; seed < 4000; ++seed) {
        std::mt19937 random(seed);
        const auto upto = [&random](int most) {
            return static_cast<int>(random() % static_cast<unsigned>(most + 1));
        };
        std::string text(static_cast<std::size_t>(upto(60)), ' ');
        for (char& c : text) {
            c = signs[static_cast<std::size_t>(upto(static_cast<int>(signs.size()) - 1))];
        }
        const double width = upto(400);
        const bool wrap = upto(4) != 0;
        const MeasuredLine line = measured(text, upto(1) == 0);
        const LineLayout layout(line, LineRoom{width, 40, wrap});
        SCOPED_TRACE("seed " + std::to_string(seed) + ": " + text);
        int next = 0;
        for (int row = 0; row < layout.rows(); ++row) {
            ASSERT_EQ(layout.row_start(row), next);
            next = layout.row_end(row);
            const Plain plain = plain_row(line, layout, row, 40);
            const std::size_t count = plain.order.size();
            // It is filled as far as there is room, and no further but with blanks.
            double solid = 0; // without the blanks at the end
            std::size_t letters = 0;
            double all = 0;
            for (std::size_t i = 0; i < count; ++i) {
                all += plain.width[i];
                if (!line.letters[plain.first + i].blank) {
                    solid = all;
                    letters = i + 1;
                }
            }
            ASSERT_DOUBLE_EQ(layout.right(row) - layout.left(row), all);
            if (wrap && letters > 1) {
                ASSERT_LE(solid, width);
            }
            const auto edge = [&](std::size_t i) {
                return plain.level[i] % 2 == 0 ? plain.x[i] : plain.x[i] + plain.width[i];
            };
            for (std::size_t i = 0; i < count; ++i) {
                const int place = line.letters[plain.first + i].at;
                ASSERT_EQ(layout.row_of(place), row);
                ASSERT_DOUBLE_EQ(layout.x_of(place), edge(i)) << place;
            }
            const double x = upto(600) - 100;
            const int near = layout.place_at(row, x);
            const bool last = row + 1 == layout.rows();
            double nearest = last ? std::abs(layout.x_of(layout.characters()) - x) : 1e9;
            for (std::size_t i = 0; i < count; ++i) {
                nearest = std::min(nearest, std::abs(edge(i) - x));
            }
            ASSERT_EQ(layout.row_of(near), row);
            ASSERT_DOUBLE_EQ(std::abs(layout.x_of(near) - x), nearest);
            // A selection covers its letters, no more, and touching stretches are one.
            const int from = upto(layout.characters());
            const int to = from + upto(layout.characters() - from);
            const auto covered = layout.stretches(row, from, to);
            for (std::size_t i = 0; i < count; ++i) {
                const int place = line.letters[plain.first + i].at;
                const double middle = plain.x[i] + plain.width[i] / 2;
                const auto holds = [middle](const LineLayout::Stretch& s) {
                    return middle > s.x && middle < s.x + s.width;
                };
                ASSERT_EQ(std::count_if(covered.begin(), covered.end(), holds),
                          place >= from && place < to ? 1 : 0);
            }
            for (std::size_t i = 1; i < covered.size(); ++i) {
                ASSERT_GT(covered[i].x, covered[i - 1].x + covered[i - 1].width);
            }
            // Every letter in view but a tab is painted once, where it stands.
            const double view = upto(300);
            const auto pieces = layout.pieces(row, view, view + 60);
            for (std::size_t i = 0; i < count; ++i) {
                const int place = line.letters[plain.first + i].at;
                int painted = 0;
                for (const LineLayout::Piece& piece : pieces) {
                    if (place < piece.from || place >= piece.to) {
                        continue;
                    }
                    ++painted;
                    double at = piece.x; // of the letter, when the piece is painted from there
                    for (std::size_t j = 0; j < count; ++j) {
                        const int other = line.letters[plain.first + j].at;
                        const bool before = piece.right_to_left ? other > place : other < place;
                        if (before && other >= piece.from && other < piece.to) {
                            at += plain.width[j];
                        }
                    }
                    ASSERT_DOUBLE_EQ(at, plain.x[i]);
                }
                const bool in_view = plain.x[i] + plain.width[i] > view && plain.x[i] < view + 60;
                ASSERT_LE(painted, 1);
                if (line.letters[plain.first + i].tab) {
                    ASSERT_EQ(painted, 0);
                } else if (in_view) {
                    ASSERT_EQ(painted, 1) << place;
                }
            }
        }
        ASSERT_EQ(next, layout.characters());
    }
}

TEST(LineLayoutTest, ALineOfAMillionLettersIsQuick) {
    std::string text(1000000, 'a');
    for (std::size_t i = 7; i < text.size(); i += 8) {
        text[i] = ' ';
    }
    MeasuredLine line = measured(text);
    const auto begin = std::chrono::steady_clock::now();
    const LineLayout whole(std::move(line), LineRoom{800, 40, false});
    for (int i = 0; i < 1000; ++i) {
        ASSERT_EQ(whole.place_at(0, whole.x_of(i * 1000)), i * 1000);
        ASSERT_LE(whole.pieces(0, i * 10000.0, i * 10000.0 + 800).size(), 1U);
    }
    const std::chrono::duration<double, std::milli> time = std::chrono::steady_clock::now() - begin;
    RecordProperty("milliseconds", static_cast<int>(time.count()));
    EXPECT_LT(time.count(), 1000);
}

} // namespace
