// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// StreamHasher and hash_file_blocking: vh64, Vermilion's own 64-bit hash of a file's bytes.

#include "core/file_hash.h"

#include <fcntl.h>
#include <glib.h>
#include <unistd.h>

#include <cerrno>
#include <vector>

namespace vermilion {

namespace {

constexpr std::size_t kBlockSize = 64 * 1024;

// The lanes' start values: the first 64 bits of the fractional parts of the square roots of 2, 3,
// 5 and 7 (SHA-512's first four starting values; the first made odd).
constexpr std::uint64_t kLane0 = 0x6A09E667F3BCC909ULL;
constexpr std::uint64_t kLane1 = 0xBB67AE8584CAA73BULL;
constexpr std::uint64_t kLane2 = 0x3C6EF372FE94F82BULL;
constexpr std::uint64_t kLane3 = 0xA54FF53A5F1D36F1ULL;
// The multipliers: 2^64 divided by the golden ratio, and the square roots of 13 and 11 as above.
constexpr std::uint64_t kMultiplier1 = 0x9E3779B97F4A7C15ULL;
constexpr std::uint64_t kMultiplier2 = 0x9B05688C2B3E6C1FULL;
constexpr std::uint64_t kMultiplier3 = 0x510E527FADE682D1ULL;

std::uint64_t rotate_left(std::uint64_t value, int bits) {
    return (value << bits) | (value >> (64 - bits));
}

// Byte 0 is the lowest byte, so the value is the same on every machine.
std::uint64_t read_word(const unsigned char* bytes, std::size_t count) {
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < count; ++i) {
        value |= static_cast<std::uint64_t>(bytes[i]) << (8 * i);
    }
    return value;
}

std::uint64_t mix(std::uint64_t lane, std::uint64_t word) {
    return rotate_left(lane ^ (word * kMultiplier1), 31) * kMultiplier2;
}

// SplitMix64's final scramble (Sebastiano Vigna, 2015, public domain).
std::uint64_t scramble(std::uint64_t h) {
    h ^= h >> 30;
    h *= 0xBF58476D1CE4E5B9ULL;
    h ^= h >> 27;
    h *= 0x94D049BB133111EBULL;
    h ^= h >> 31;
    return h;
}

// One 32-byte stripe: word i is mixed into lane i, for i from 0 to 3.
void mix_stripe(std::uint64_t lanes[4], const unsigned char* bytes) {
    for (int i = 0; i < 4; ++i) {
        lanes[i] = mix(lanes[i], read_word(bytes + 8 * i, 8));
    }
}

} // namespace

StreamHasher::StreamHasher() : lanes_{kLane0, kLane1, kLane2, kLane3} {}

void StreamHasher::update(const char* data, std::size_t size) {
    if (size == 0) {
        return;
    }
    const unsigned char* bytes = reinterpret_cast<const unsigned char*>(data);
    length_ += size;
    std::size_t at = 0;
    if (waiting_count_ > 0) {
        std::size_t take = size;
        const std::size_t space = 32 - waiting_count_;
        if (take > space) {
            take = space;
        }
        for (std::size_t i = 0; i < take; ++i) {
            waiting_[waiting_count_ + i] = bytes[i];
        }
        waiting_count_ += take;
        at = take;
        if (waiting_count_ < 32) {
            return;
        }
        mix_stripe(lanes_, waiting_);
        waiting_count_ = 0;
    }
    while (size - at >= 32) {
        mix_stripe(lanes_, bytes + at);
        at += 32;
    }
    const std::size_t left = size - at;
    for (std::size_t i = 0; i < left; ++i) {
        waiting_[i] = bytes[at + i];
    }
    waiting_count_ = left;
}

std::uint64_t StreamHasher::digest() const {
    std::uint64_t lanes[4] = {lanes_[0], lanes_[1], lanes_[2], lanes_[3]};
    const std::size_t whole_words = waiting_count_ / 8;
    for (std::size_t i = 0; i < whole_words; ++i) {
        lanes[i] = mix(lanes[i], read_word(waiting_ + 8 * i, 8));
    }
    const std::size_t leftover = waiting_count_ % 8;
    if (leftover > 0) {
        lanes[whole_words] =
            mix(lanes[whole_words], read_word(waiting_ + 8 * whole_words, leftover));
    }
    std::uint64_t h = length_ * kMultiplier3;
    for (int i = 0; i < 4; ++i) {
        h = rotate_left((h ^ lanes[i]) * kMultiplier2, 29);
    }
    return scramble(h);
}

std::uint64_t hash_bytes(const char* data, std::size_t size) {
    StreamHasher hasher;
    hasher.update(data, size);
    return hasher.digest();
}

Result<FileHash> hash_file_blocking(const std::string& path) {
    int fd = -1;
    while (true) {
        fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            break;
        }
        if (errno != EINTR) {
            return Result<FileHash>::err(
                Error{"Could not read " + path + ": " + g_strerror(errno)});
        }
    }

    std::vector<char> block(kBlockSize);
    StreamHasher hasher;
    std::uint64_t size = 0;
    for (;;) {
        ssize_t n = -1;
        while (true) {
            n = ::read(fd, block.data(), block.size());
            if (n >= 0) {
                break;
            }
            if (errno != EINTR) {
                break;
            }
        }
        if (n < 0) {
            std::string reason = g_strerror(errno);
            ::close(fd);
            return Result<FileHash>::err(Error{"Could not read " + path + ": " + reason});
        }
        if (n == 0) {
            break;
        }
        hasher.update(block.data(), static_cast<std::size_t>(n));
        size += static_cast<std::uint64_t>(n);
    }
    ::close(fd);

    FileHash out;
    out.size = size;
    out.hash = hasher.digest();
    return Result<FileHash>::ok(out);
}

} // namespace vermilion
