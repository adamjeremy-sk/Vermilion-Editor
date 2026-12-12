// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the file hash's key: the order of its sources, the weak key and the process's key.

#include <gtest/gtest.h>

#include <glib.h>
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "core/hash_key.h"
#include "core/log.h"

namespace {

using vermilion::KeySource;
using vermilion::KeySources;
using vermilion::kHashKeyBytes;
using vermilion::kWeakKeyWarning;
using vermilion::MadeKey;
using vermilion::make_hash_key;
using vermilion::process_hash_key;
using vermilion::system_key_sources;

// What the fake sources saw: how often each was called, and the size it was last asked for.
int kernel_calls = 0;
int device_calls = 0;
std::size_t asked_size = 0;

// A kernel that gives the bytes 00 to 0F.
bool counting_kernel(unsigned char* out, std::size_t size) {
    ++kernel_calls;
    asked_size = size;
    for (std::size_t i = 0; i < size; ++i) {
        out[i] = static_cast<unsigned char>(i);
    }
    return true;
}

// A kernel that fails, leaving a byte behind that must not be used.
bool failing_kernel(unsigned char* out, std::size_t size) {
    ++kernel_calls;
    asked_size = size;
    out[0] = 0xEE;
    return false;
}

// A device that gives the bytes F0 to FF.
bool high_device(unsigned char* out, std::size_t size) {
    ++device_calls;
    asked_size = size;
    for (std::size_t i = 0; i < size; ++i) {
        out[i] = static_cast<unsigned char>(0xF0 + i);
    }
    return true;
}

bool failing_device(unsigned char* /*out*/, std::size_t size) {
    ++device_calls;
    asked_size = size;
    return false;
}

KeySources sources_of(KeySource kernel, KeySource device) {
    KeySources sources;
    sources.kernel = kernel;
    sources.device = device;
    return sources;
}

// Each test starts with no calls counted, and keeps the warnings logged in Vermilion's domain.
class HashKeyTest : public ::testing::Test {
protected:
    void SetUp() override {
        kernel_calls = 0;
        device_calls = 0;
        asked_size = 0;
        handler_ = g_log_set_handler_full(
            vermilion::logging::kDomain, G_LOG_LEVEL_WARNING,
            [](const gchar*, GLogLevelFlags, const gchar* message, gpointer data) {
                static_cast<std::vector<std::string>*>(data)->push_back(message);
            },
            &warnings_, nullptr);
    }

    void TearDown() override { g_log_remove_handler(vermilion::logging::kDomain, handler_); }

    std::vector<std::string> warnings_;
    guint handler_ = 0;
};

TEST_F(HashKeyTest, TheKernelsBytesMakeTheKey) {
    const MadeKey made = make_hash_key(sources_of(counting_kernel, high_device));
    EXPECT_EQ(made.key.k0, 0x0706050403020100ULL);
    EXPECT_EQ(made.key.k1, 0x0F0E0D0C0B0A0908ULL);
    EXPECT_FALSE(made.weak);
    EXPECT_EQ(kernel_calls, 1);
    EXPECT_EQ(device_calls, 0);
    EXPECT_EQ(asked_size, kHashKeyBytes);
    EXPECT_TRUE(warnings_.empty());
}

TEST_F(HashKeyTest, TheDeviceIsTriedWhenTheKernelFails) {
    const MadeKey made = make_hash_key(sources_of(failing_kernel, high_device));
    EXPECT_EQ(made.key.k0, 0xF7F6F5F4F3F2F1F0ULL);
    EXPECT_EQ(made.key.k1, 0xFFFEFDFCFBFAF9F8ULL);
    EXPECT_FALSE(made.weak);
    EXPECT_EQ(kernel_calls, 1);
    EXPECT_EQ(device_calls, 1);
    EXPECT_EQ(asked_size, kHashKeyBytes);
    EXPECT_TRUE(warnings_.empty());
}

TEST_F(HashKeyTest, AMissingSourceCountsAsFailed) {
    const MadeKey from_device = make_hash_key(sources_of(nullptr, high_device));
    EXPECT_EQ(from_device.key.k0, 0xF7F6F5F4F3F2F1F0ULL);
    EXPECT_FALSE(from_device.weak);
    EXPECT_TRUE(make_hash_key(sources_of(failing_kernel, nullptr)).weak);
    EXPECT_TRUE(make_hash_key(sources_of(nullptr, nullptr)).weak);
    EXPECT_EQ(warnings_.size(), 2u);
}

TEST_F(HashKeyTest, BothFailingGiveAWeakKeyFromTheClockAndTheProcess) {
    const std::int64_t before = g_get_real_time();
    const MadeKey made = make_hash_key(sources_of(failing_kernel, failing_device));
    const std::int64_t after = g_get_real_time();
    EXPECT_TRUE(made.weak);
    EXPECT_GE(made.key.k0, static_cast<std::uint64_t>(before));
    EXPECT_LE(made.key.k0, static_cast<std::uint64_t>(after));
    EXPECT_EQ(made.key.k1 & 0x3FFFFFULL, static_cast<std::uint64_t>(getpid()));
    EXPECT_NE(made.key.k1 >> 22, 0u);
    EXPECT_EQ(kernel_calls, 1);
    EXPECT_EQ(device_calls, 1);
    ASSERT_EQ(warnings_.size(), 1u);
    EXPECT_EQ(warnings_[0], kWeakKeyWarning);
}

// Each of this system's sources fills all 16 bytes, and two calls give different bytes in both
// halves (the same 8 bytes twice would happen once in 2^64 calls).
TEST_F(HashKeyTest, TheSystemSourcesGiveFreshBytes) {
    const KeySources sources = system_key_sources();
    ASSERT_NE(sources.kernel, nullptr);
    ASSERT_NE(sources.device, nullptr);
    for (KeySource source : {sources.kernel, sources.device}) {
        unsigned char first[kHashKeyBytes] = {};
        unsigned char second[kHashKeyBytes] = {};
        ASSERT_TRUE(source(first, kHashKeyBytes));
        ASSERT_TRUE(source(second, kHashKeyBytes));
        EXPECT_NE(std::memcmp(first, second, 8), 0);
        EXPECT_NE(std::memcmp(first + 8, second + 8, 8), 0);
    }
}

TEST_F(HashKeyTest, TheProcessKeyIsMadeOnceAndIsStrong) {
    const MadeKey& first = process_hash_key();
    const MadeKey copy = first;
    const MadeKey& second = process_hash_key();
    EXPECT_EQ(&first, &second);
    EXPECT_EQ(second.key.k0, copy.key.k0);
    EXPECT_EQ(second.key.k1, copy.key.k1);
    EXPECT_FALSE(first.weak);
    EXPECT_TRUE(warnings_.empty());
}

} // namespace
