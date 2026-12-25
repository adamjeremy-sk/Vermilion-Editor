// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// One file monitor and a debounce timer: any event on the file means "look again".

#include "ui/file_watcher.h"

#include <algorithm>
#include <utility>

#include "core/file_rewrite.h"

namespace vermilion::ui {

FileWatcher::FileWatcher(std::unique_ptr<DebounceTimer> timer, std::function<void()> look,
                         unsigned delay_ms)
    : timer_(std::move(timer)), look_(std::move(look)), delay_ms_(delay_ms) {}

FileWatcher::~FileWatcher() {
    stop();
}

void FileWatcher::watch(const std::string& path) {
    if (path.empty()) {
        stop();
        return;
    }
    if (static_cast<bool>(monitor_) && path == path_) {
        return;
    }
    stop();
    monitor_ = monitor(path, changed_);
    if (static_cast<bool>(monitor_)) {
        path_ = path;
        follow_link();
    }
}

FileWatcher::Monitor FileWatcher::monitor(const std::string& path,
                                          gtkx::SignalConnection& changed) {
    auto file = gtkx::ObjectPtr<GFile>::adopt(g_file_new_for_path(path.c_str()));
    GError* raw = nullptr;
    GFileMonitor* monitor = g_file_monitor_file(file.get(), G_FILE_MONITOR_NONE, nullptr, &raw);
    if (raw != nullptr) {
        g_error_free(raw);
    }
    if (monitor == nullptr) {
        return Monitor();
    }
    changed = gtkx::connect<void(GFileMonitor*, GFile*, GFile*, GFileMonitorEvent)>(
        monitor, "changed",
        [this](GFileMonitor*, GFile*, GFile*, GFileMonitorEvent) { on_event(); });
    return Monitor::adopt(monitor);
}

// Again after every burst of events: the link may lead elsewhere since.
void FileWatcher::follow_link() {
    looks_ = std::make_unique<BackgroundScope>();
    looks_->run<std::string>(
        [path = path_](const CancelCheck& /*cancelled*/) {
            const Result<std::string> end = link_target(path);
            return end && end.value() != path ? end.value() : std::string();
        },
        [this](const std::string& end) {
            if (end == end_) {
                return;
            }
            end_changed_.disconnect();
            end_monitor_ = end.empty() ? Monitor() : monitor(end, end_changed_);
            end_ = static_cast<bool>(end_monitor_) ? end : std::string();
        },
        BackgroundPriority::Own);
}

void FileWatcher::stop() {
    timer_->stop();
    waiting_since_ms_ = 0;
    changed_.disconnect();
    if (static_cast<bool>(monitor_)) {
        g_file_monitor_cancel(monitor_.get());
    }
    monitor_ = Monitor();
    path_.clear();
    looks_.reset();
    end_changed_.disconnect();
    end_monitor_ = Monitor();
    end_.clear();
}

void FileWatcher::on_event() {
    const std::int64_t now = g_get_monotonic_time() / 1000;
    if (waiting_since_ms_ == 0) {
        waiting_since_ms_ = now;
    }
    const std::int64_t left = waiting_since_ms_ + kLongestWaitMs - now;
    const auto delay = std::clamp<std::int64_t>(left, 0, delay_ms_);
    timer_->start(static_cast<unsigned>(delay), [this] {
        waiting_since_ms_ = 0;
        follow_link();
        look_();
    });
}

} // namespace vermilion::ui
