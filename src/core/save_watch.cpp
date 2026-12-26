// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The count of the saves under way, and the work that waits for them.

#include "core/save_watch.h"

#include <condition_variable>
#include <mutex>
#include <utility>
#include <vector>

#include "core/log.h"

namespace vermilion {

namespace {

struct Watch {
    std::mutex mutex;
    std::condition_variable ended;
    int count = 0;
    bool unwritten = false; // a save has failed since the first piece of `work` came
    std::vector<std::function<void()>> work;
};

// Never destroyed: a save that hangs can still end while the process does.
Watch& watch() {
    static Watch* const one = new Watch;
    return *one;
}

} // namespace

SaveUnderWay::SaveUnderWay() {
    const std::lock_guard<std::mutex> lock(watch().mutex);
    ++watch().count;
}

// The work is done before the save counts as ended, so that end_saves() waits for it too. The lock
// is let go while it runs, and what has come meanwhile is done as well.
SaveUnderWay::~SaveUnderWay() {
    std::unique_lock<std::mutex> lock(watch().mutex);
    if (!written_.load()) {
        watch().unwritten = true;
    }
    while (watch().count == 1 && !watch().work.empty()) {
        std::vector<std::function<void()>> work;
        work.swap(watch().work);
        const bool drop = watch().unwritten;
        lock.unlock();
        for (const std::function<void()>& next : work) {
            if (!drop) {
                next();
            }
        }
        work.clear();
        lock.lock();
    }
    --watch().count;
    lock.unlock();
    watch().ended.notify_all();
}

void SaveUnderWay::written() {
    written_.store(true);
}

bool saves_under_way() {
    const std::lock_guard<std::mutex> lock(watch().mutex);
    return watch().count > 0;
}

void after_saves(std::function<void()> work) {
    {
        const std::lock_guard<std::mutex> lock(watch().mutex);
        if (watch().count > 0) {
            if (watch().work.empty()) {
                watch().unwritten = false;
            }
            watch().work.push_back(std::move(work));
            return;
        }
    }
    work();
}

bool end_saves(std::chrono::milliseconds limit) {
    std::unique_lock<std::mutex> lock(watch().mutex);
    if (watch().ended.wait_for(lock, limit, [] { return watch().count == 0; })) {
        return true;
    }
    lock.unlock();
    logging::warning("the program ends while a file is still being written");
    return false;
}

} // namespace vermilion
