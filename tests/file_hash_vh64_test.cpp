// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for vh64, the file hash: pinned values on every path of the code, and checks of its mixing.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "core/file_hash.h"

namespace {

using vermilion::hash_bytes;

// The pattern of file_hash_test.cpp: not periodic, byte i is (i * 7 + i / 13) % 251.
std::string sample_bytes(std::size_t length) {
    std::string bytes;
    for (std::size_t i = 0; i < length; ++i) {
        bytes.push_back(static_cast<char>((i * 7 + i / 13) % 251));
    }
    return bytes;
}

std::uint64_t hash_of(const std::string& bytes) {
    return hash_bytes(bytes.data(), bytes.size());
}

// The pattern at lengths that each take another path through the code. The values are vh64's own:
// a change of any of them means the hash changed.
TEST(Vh64, PinnedValuesOnEveryPath) {
    struct Pinned {
        std::size_t length;
        std::uint64_t hash;
    };
    const Pinned pinned[] = {
        {1, 0x8C83B8953D297BE6ULL},    // a partial word only
        {7, 0x185DD7AFD43FC4C0ULL},    // the longest partial word
        {8, 0xF2E7493344DEA132ULL},    // one whole word
        {31, 0x2CEDFAF3452390E0ULL},   // three whole words and a partial one
        {32, 0xF9CF1E701979AA93ULL},   // one stripe
        {33, 0x482B2DCE3BD596FDULL},   // a stripe and a partial word
        {64, 0x070F45D37A573F3FULL},   // two stripes
        {1000, 0xD885A22B8FAB91C4ULL}, // many stripes and a tail
    };
    for (const Pinned& p : pinned) {
        EXPECT_EQ(hash_of(sample_bytes(p.length)), p.hash) << "length " << p.length;
    }
}

// One flipped input bit, over 200 random inputs of each length (a fixed seed: the C++ standard
// fixes std::mt19937_64's sequence): every output bit flips between 47.5% and 52.5% of the time,
// and every input bit changes every output bit between 25% and 75% of the time. A hash without its
// final scramble fails at 64 bytes.
TEST(Vh64, EveryInputBitReachesEveryOutputBit) {
    constexpr int kInputs = 200;
    for (std::size_t length : {3, 8, 20, 64}) {
        std::mt19937_64 generator(20261203);
        const std::size_t bits = length * 8;
        std::vector<long> per_output(64, 0);
        std::vector<long> per_pair(bits * 64, 0);
        std::string input(length, '\0');
        for (int round = 0; round < kInputs; ++round) {
            for (char& byte : input) {
                byte = static_cast<char>(generator() & 0xFFU);
            }
            const std::uint64_t before = hash_of(input);
            for (std::size_t bit = 0; bit < bits; ++bit) {
                const char mask = static_cast<char>(1U << (bit % 8));
                input[bit / 8] = static_cast<char>(input[bit / 8] ^ mask);
                const std::uint64_t changed = before ^ hash_of(input);
                input[bit / 8] = static_cast<char>(input[bit / 8] ^ mask);
                for (std::size_t out = 0; out < 64; ++out) {
                    const long flipped = static_cast<long>((changed >> out) & 1U);
                    per_output[out] += flipped;
                    per_pair[bit * 64 + out] += flipped;
                }
            }
        }
        const double flips = static_cast<double>(kInputs) * static_cast<double>(bits);
        double worst_output = 0.0;
        for (long count : per_output) {
            worst_output = std::fmax(worst_output, std::fabs(count / flips - 0.5));
        }
        double worst_pair = 0.0;
        for (long count : per_pair) {
            worst_pair =
                std::fmax(worst_pair, std::fabs(count / static_cast<double>(kInputs) - 0.5));
        }
        EXPECT_LT(worst_output, 0.025) << "length " << length;
        EXPECT_LT(worst_pair, 0.25) << "length " << length;
    }
}

// The length is part of the hash: runs of zero bytes of every length from 0 to 256 all differ.
TEST(Vh64, ZeroRunsOfEveryLengthDiffer) {
    const std::string zeros(256, '\0');
    std::set<std::uint64_t> seen;
    for (std::size_t length = 0; length <= zeros.size(); ++length) {
        seen.insert(hash_bytes(zeros.data(), length));
    }
    EXPECT_EQ(seen.size(), 257U);
}

TEST(Vh64, EverySingleByteChangeChangesTheHash) {
    std::string bytes = sample_bytes(5000);
    const std::uint64_t whole = hash_of(bytes);
    int unchanged = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<char>(bytes[i] ^ 0x01);
        if (hash_of(bytes) == whole) {
            ++unchanged;
        }
        bytes[i] = static_cast<char>(bytes[i] ^ 0x01);
    }
    EXPECT_EQ(unchanged, 0);
}

// The bytes are read the same way wherever they sit in memory.
TEST(Vh64, SameBytesAtEveryOffsetGiveTheSameHash) {
    const std::string bytes = sample_bytes(300);
    for (std::size_t offset = 1; offset <= 7; ++offset) {
        const std::string shifted = std::string(offset, 'x') + bytes;
        for (std::size_t length = 0; length <= bytes.size(); ++length) {
            ASSERT_EQ(hash_bytes(shifted.data() + offset, length), hash_bytes(bytes.data(), length))
                << "offset " << offset << ", length " << length;
        }
    }
}

} // namespace
