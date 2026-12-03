// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A fast 64-bit hash of a file's bytes (vh64, Vermilion's own), fed in blocks or read from a path,
// to tell a real change from a touch.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "core/result.h"

namespace vermilion {

// The size of a file and the hash of its bytes, as read in one pass.
struct FileHash {
    std::uint64_t size = 0;
    std::uint64_t hash = 0;
};

// vh64 over the bytes fed so far: Vermilion's own 64-bit hash (four lanes of multiply and rotate,
// then SplitMix64's final scramble), the same on every machine because the bytes are read in a
// fixed order. The digest does not depend on where the blocks are split; empty blocks are allowed;
// digest() may be called at any time and does not change the state, so more bytes can follow. Not
// for secrets: the hash is not cryptographic.
class StreamHasher {
public:
    StreamHasher();
    StreamHasher(const StreamHasher&) = delete;
    StreamHasher& operator=(const StreamHasher&) = delete;

    void update(const char* data, std::size_t size);

    std::uint64_t digest() const;

private:
    std::uint64_t lanes_[4] = {};    // the four lanes; the constructor sets their start values
    unsigned char waiting_[32] = {}; // bytes not mixed yet: always fewer than 32
    std::size_t waiting_count_ = 0;  // how many bytes of waiting_ are in use
    std::uint64_t length_ = 0;       // every byte fed so far
};

// The hash of a whole buffer: the same value StreamHasher gives for the same bytes.
std::uint64_t hash_bytes(const char* data, std::size_t size);

// Reads the file at `path` in blocks of 64 KiB and returns its size and hash. Blocks the calling
// thread: call it from a worker thread when the file can be large. An error (the file is missing,
// not readable, a directory, or a read fails half way) is returned with the path and the system's
// reason in its message; nothing is thrown and nothing is written.
Result<FileHash> hash_file_blocking(const std::string& path);

} // namespace vermilion
