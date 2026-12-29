// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Asks /proc, through realpath(), for the name that everybody can open.

#include "core/own_name.h"

#include <climits>
#include <cstdlib>
#include <memory>
#include <string_view>

#include <sys/stat.h>
#include <unistd.h>

namespace vermilion {

namespace {

bool begins(const std::string& path, std::string_view with) {
    return path.compare(0, with.size(), with) == 0;
}

std::string real_path(const std::string& path) {
    const std::unique_ptr<char, decltype(&std::free)> real(::realpath(path.c_str(), nullptr),
                                                           &std::free);
    return real != nullptr ? std::string(real.get()) : std::string();
}

} // namespace

bool is_own_name(const std::string& path) {
    constexpr int kMostLinks = 40;
    std::string at = path;
    for (int i = 0; i < kMostLinks; ++i) {
        if (at == "/dev/stdin" || at == "/dev/stdout" || at == "/dev/stderr" ||
            begins(at, "/dev/fd/") || begins(at, "/proc/self/") ||
            begins(at, "/proc/thread-self/")) {
            return true;
        }
        char to[PATH_MAX];
        const ssize_t length = ::readlink(at.c_str(), to, sizeof to);
        if (length <= 0) {
            return false;
        }
        const std::string next(to, static_cast<std::size_t>(length));
        at = next.front() == '/' ? next : at.substr(0, at.rfind('/') + 1) + next;
    }
    return false;
}

OwnName look_at_own_name(const std::string& path) {
    OwnName name;
    struct stat found {};
    if (::stat(path.c_str(), &found) != 0) {
        // "/proc/self/cwd/new.txt" can still be made: in a folder that has a name for everybody.
        const std::string folder = real_path(path.substr(0, path.rfind('/')));
        if (!folder.empty() && !begins(folder, "/proc/")) {
            name.path = folder + path.substr(path.rfind('/'));
        }
        return name;
    }
    if (S_ISDIR(found.st_mode)) {
        name.kind = PathKind::Directory;
        return name;
    }
    if (!S_ISREG(found.st_mode)) {
        name.kind = PathKind::Other;
        return name;
    }
    name.kind = PathKind::File;
    const std::string real = real_path(path);
    struct stat there {};
    if (!real.empty() && ::stat(real.c_str(), &there) == 0 && there.st_dev == found.st_dev &&
        there.st_ino == found.st_ino) {
        name.path = real;
    }
    return name;
}

} // namespace vermilion
