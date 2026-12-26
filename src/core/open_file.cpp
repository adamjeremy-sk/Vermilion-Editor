// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// open_file(): the open tried again while another program holds a lease.

#include "core/open_file.h"

#include <fcntl.h>
#include <glib.h>

#include <cerrno>

namespace vermilion {

int open_file_at(int folder, const char* path, int flags, std::int64_t lease_wait_us) {
    constexpr gulong kPauseUs = 20'000;
    const std::int64_t end = g_get_monotonic_time() + lease_wait_us;
    for (;;) {
        const int fd = ::openat(folder, path, flags | O_CLOEXEC | O_NOCTTY | O_NONBLOCK);
        if (fd >= 0) {
            return fd;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno != EWOULDBLOCK || g_get_monotonic_time() >= end) {
            return -1;
        }
        g_usleep(kPauseUs);
    }
}

int open_file(const char* path, int flags, std::int64_t lease_wait_us) {
    return open_file_at(AT_FDCWD, path, flags, lease_wait_us);
}

} // namespace vermilion
