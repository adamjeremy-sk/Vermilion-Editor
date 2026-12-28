// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the rows of lines: compared with a plain list through random changes.

#include "text/line_rows.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <numeric>
#include <random>
#include <vector>

namespace {

using vermilion::LineRows;

TEST(LineRowsTest, AnyChangesGiveWhatAPlainListGives) {
    for (unsigned seed = 0; seed < 40; ++seed) {
        std::mt19937 random(seed);
        const auto upto = [&random](int most) {
            return static_cast<int>(random() % static_cast<unsigned>(most + 1));
        };
        std::vector<int> list(static_cast<std::size_t>(1 + upto(5000)), 1);
        LineRows rows(static_cast<int>(list.size()));
        for (int step = 0; step < 300; ++step) {
            const int size = static_cast<int>(list.size());
            const int from = upto(size);
            const int to = from + upto(std::min(size - from, upto(9) == 0 ? size : 30));
            const int what = upto(3);
            if (what == 0) {
                const int count = upto(3);
                rows.set(from, to, count);
                std::fill(list.begin() + from, list.begin() + to, count);
            } else if (what == 1) {
                const int added = upto(upto(9) == 0 ? 2000 : 20);
                rows.replace(from, to - from, added);
                list.erase(list.begin() + from, list.begin() + to);
                list.insert(list.begin() + from, static_cast<std::size_t>(added), 1);
            } else {
                for (int i = 0; i < 40 && !list.empty(); ++i) {
                    const int line = upto(static_cast<int>(list.size()) - 1);
                    const int count = upto(5);
                    rows.set(line, count);
                    list[static_cast<std::size_t>(line)] = count;
                }
            }
            const std::int64_t all = std::accumulate(list.begin(), list.end(), std::int64_t{0});
            ASSERT_EQ(rows.lines(), static_cast<int>(list.size()));
            ASSERT_EQ(rows.rows(), all) << "seed " << seed << ", step " << step;
            const int line = upto(rows.lines());
            const std::int64_t above =
                std::accumulate(list.begin(), list.begin() + line, std::int64_t{0});
            ASSERT_EQ(rows.rows_above(line), above) << "seed " << seed << ", step " << step;
            if (line < rows.lines()) {
                const int count = list[static_cast<std::size_t>(line)];
                ASSERT_EQ(rows.rows_of(line), count);
                if (count > 0) {
                    const LineRows::Place place = rows.at(above + count - 1);
                    ASSERT_EQ(place.line, line);
                    ASSERT_EQ(place.row, count - 1);
                }
            }
        }
    }
}

TEST(LineRowsTest, ARowOutsideIsTheNearerEnd) {
    LineRows rows(3);
    rows.set(2, 4);
    EXPECT_EQ(rows.at(-1).line, 0);
    EXPECT_EQ(rows.at(99).line, 2);
    EXPECT_EQ(rows.at(99).row, 3);
    rows.set(0, 3, 0); // all of it folded away
    EXPECT_EQ(rows.rows(), 0);
    EXPECT_EQ(rows.at(0).line, 2);
}

// Millions of lines, each with another number of rows than the one before.
TEST(LineRowsTest, AVeryLongTextIsAnsweredAtOnce) {
    constexpr int kLines = 2000000;
    LineRows rows(kLines);
    for (int line = 0; line < 200000; ++line) {
        rows.set(line * 10, 2 + line % 3);
    }
    const auto before = std::chrono::steady_clock::now();
    std::int64_t sum = 0;
    for (int i = 0; i < 1000; ++i) {
        sum += rows.at(rows.rows_above(i * 1999)).line - i * 1999;
    }
    EXPECT_EQ(sum, 0);
    const std::chrono::duration<double> took = std::chrono::steady_clock::now() - before;
    EXPECT_LT(took.count(), 1.0);
}

} // namespace
