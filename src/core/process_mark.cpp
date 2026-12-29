// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Reads /proc: the number of the system's start, and when a process began.

#include "core/process_mark.h"

#include <unistd.h>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace vermilion {

namespace {

std::string system_start() {
    std::ifstream file("/proc/sys/kernel/random/boot_id");
    std::string id;
    std::getline(file, id);
    return id;
}

// "pid:[4026531836]": the space that process numbers count in.
std::string number_space() {
    std::string name(64, '\0');
    const ssize_t got = ::readlink("/proc/self/ns/pid", name.data(), name.size());
    name.resize(got > 0 ? static_cast<std::size_t>(got) : 0);
    return name;
}

// The 22nd field, in clock ticks since the start of the system. The second one is the name in
// brackets, which may hold blanks and brackets itself.
std::string process_start(const std::string& number) {
    std::ifstream file("/proc/" + number + "/stat");
    std::string line;
    std::getline(file, line);
    const std::size_t name_end = line.rfind(')');
    if (name_end == std::string::npos) {
        return {};
    }
    std::istringstream fields(line.substr(name_end + 1));
    std::string field;
    for (int i = 3; i <= 22; ++i) {
        if (!(fields >> field) || (i == 3 && field == "Z")) { // ended, and nobody has asked how
            return {};
        }
    }
    return field;
}

} // namespace

std::string own_process_mark() {
    const std::string system = system_start();
    const std::string number = std::to_string(::getpid());
    const std::string start = process_start(number);
    if (system.empty() || start.empty()) {
        return {};
    }
    return system + " " + number + " " + start + " " + number_space();
}

bool process_may_run(std::string_view mark) {
    std::istringstream words{std::string(mark)};
    std::string system;
    std::string number;
    std::string start;
    std::string space;
    if (!(words >> system >> number >> start) ||
        !std::all_of(number.begin(), number.end(), [](char c) { return c >= '0' && c <= '9'; }) ||
        system != system_start()) {
        return false;
    }
    words >> space;
    return space != number_space() || start == process_start(number);
}

} // namespace vermilion
