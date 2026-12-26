// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The names of a save's new files, their lock, and the removal of old ones.

#include "core/save_leftovers.h"

#include <dirent.h>
#include <fcntl.h>
#include <glib.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <memory>
#include <mutex>
#include <set>
#include <vector>

namespace vermilion {

namespace {

constexpr std::string_view kStart = ".vermilion-";

enum class Leftover { None, Young, Old };

// What the file `name` of the folder is, looked at through one descriptor, so that what is judged
// is what is removed.
Leftover look_at(int folder, const char* name, std::int64_t now_s) {
    const int fd =
        ::openat(folder, name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK | O_NOCTTY);
    if (fd < 0) {
        return Leftover::None;
    }
    struct stat st {};
    struct stat named {};
    const bool own = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == ::geteuid() &&
                     st.st_nlink == 1 && ::flock(fd, LOCK_EX | LOCK_NB) == 0 &&
                     ::fstatat(folder, name, &named, AT_SYMLINK_NOFOLLOW) == 0 &&
                     named.st_ino == st.st_ino && named.st_dev == st.st_dev;
    ::close(fd);
    if (!own) {
        return Leftover::None;
    }
    return now_s - st.st_mtim.tv_sec >= kLeftoverAgeS ? Leftover::Old : Leftover::Young;
}

} // namespace

std::string new_save_name() {
    const std::unique_ptr<char, decltype(&g_free)> random(g_uuid_string_random(), &g_free);
    return std::string(kStart) + random.get();
}

bool is_save_name(std::string_view name) {
    return name.substr(0, kStart.size()) == kStart &&
           g_uuid_string_is_valid(std::string(name.substr(kStart.size())).c_str()) != FALSE;
}

void hold_save_file(int fd) {
    ::flock(fd, LOCK_EX | LOCK_NB);
}

SaveLeftovers remove_save_leftovers(int folder, std::int64_t now_s) {
    const int own = ::openat(folder, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (own < 0) {
        return {};
    }
    DIR* entries = ::fdopendir(own); // owns the descriptor from here on
    if (entries == nullptr) {
        ::close(own);
        return {};
    }
    std::vector<std::string> names;
    while (const dirent* entry = ::readdir(entries)) {
        if (is_save_name(entry->d_name)) {
            names.emplace_back(entry->d_name);
        }
    }
    ::closedir(entries);
    SaveLeftovers result;
    for (const std::string& name : names) {
        const Leftover what = look_at(folder, name.c_str(), now_s);
        if (what == Leftover::Old && ::unlinkat(folder, name.c_str(), 0) == 0) {
            ++result.removed;
        }
        result.young = result.young || what == Leftover::Young;
    }
    return result;
}

void look_for_save_leftovers(int folder, const std::string& path) {
    static std::mutex mutex;
    static std::set<std::string>* const done = new std::set<std::string>; // a save may outlive main
    {
        const std::lock_guard<std::mutex> lock(mutex);
        if (done->count(path) != 0) {
            return;
        }
    }
    if (!remove_save_leftovers(folder, g_get_real_time() / G_USEC_PER_SEC).young) {
        const std::lock_guard<std::mutex> lock(mutex);
        done->insert(path);
    }
}

} // namespace vermilion
