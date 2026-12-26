// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Opens a person's file: never waits for a pipe's other end, and waits a while for a lease.

#pragma once

#include <cstdint>

namespace vermilion {

// How long another program may take to give back its lease on a file. Samba and the kernel's NFS
// server hold one for a client that has the file open, and let go when they are asked.
inline constexpr std::int64_t kLeaseWaitUs = 10'000'000;

// open() with `flags` and O_CLOEXEC, O_NOCTTY and O_NONBLOCK: a pipe or a device that has taken the
// file's name holds nobody up. With O_NONBLOCK an open that meets a lease fails with EWOULDBLOCK
// and asks its holder to let go, so it is tried again for `lease_wait_us`. `folder` is a folder's
// descriptor that a relative `path` starts from, or AT_FDCWD. -1 with errno set when it fails. For
// a worker thread.
int open_file_at(int folder, const char* path, int flags,
                 std::int64_t lease_wait_us = kLeaseWaitUs);
int open_file(const char* path, int flags, std::int64_t lease_wait_us = kLeaseWaitUs);

} // namespace vermilion
