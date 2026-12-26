// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The steps of a save on an open file: its space, its bytes, and the old bytes put back.

#pragma once

#include <sys/stat.h>

#include <cstddef>
#include <string>
#include <string_view>

namespace vermilion {

// Each of these is false with errno set when it fails, and may block: for a worker thread.

// Writes all of `bytes` at the start of the file.
bool write_all(int fd, std::string_view bytes);

// Flushes the file to the disk. True where a file system has no such thing.
bool sync_file(int fd);

// Appends the bytes that are in the file now.
bool read_all(int fd, std::string& bytes);

// Makes `bytes` the whole file and flushes it.
bool put_bytes(int fd, std::string_view bytes);

// Asks for the space of `size` bytes, the file to be written over, before one of them is written.
// `old` is the file as it is. What a failed attempt has got it gives back.
bool reserve_space(int fd, const struct stat& old, std::size_t size);

// Puts the old bytes back after put_bytes() has failed.
bool put_back(int fd, std::string_view before);

} // namespace vermilion
