// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// One file monitor and a debounce timer: any event on the file means "look again".

#include "ui/file_watcher.h"

#include <sys/stat.h>

#include <algorithm>
#include <filesystem>
#include <utility>

#include "core/file_place.h"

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
        start_look(false);
        poll_.start(poll_ms_, [this] { poll(); });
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

// On a worker thread.
FileWatcher::Seen FileWatcher::look_behind(const std::string& path) {
    Seen seen;
    const Result<std::string> place = file_place(path);
    seen.end = place ? place.value() : std::string();
    struct stat st {};
    if (::stat(std::filesystem::path(place ? seen.end : path).parent_path().c_str(), &st) == 0) {
        seen.places[0] = st.st_dev;
        seen.places[1] = st.st_ino;
    }
    if (::stat(path.c_str(), &st) == 0) {
        seen.places[2] = st.st_dev;
        seen.places[3] = st.st_ino;
        seen.state = {st.st_size, st.st_mtim.tv_sec, st.st_mtim.tv_nsec, st.st_ctim.tv_sec,
                      st.st_ctim.tv_nsec};
    }
    return seen;
}

// Again after every burst of events: the link may lead elsewhere since.
void FileWatcher::start_look(bool polled) {
    looks_ = std::make_unique<BackgroundScope>();
    looking_ = true;
    looks_->run<Seen>(
        [path = path_](const CancelCheck& /*cancelled*/) { return look_behind(path); },
        [this, polled](const Seen& seen) {
            looking_ = false;
            on_seen(seen, polled);
        },
        BackgroundPriority::Own);
}

// A monitor watches a folder by its inode: when another folder has taken its name, or a link on the
// way leads elsewhere, it goes on watching the old one.
void FileWatcher::on_seen(const Seen& seen, bool polled) {
    const bool moved = seen_ && (seen_->end != seen.end || seen_->places[0] != seen.places[0] ||
                                 seen_->places[1] != seen.places[1]);
    const bool news =
        moved || (seen_ && (seen_->places != seen.places || seen_->state != seen.state));
    seen_ = seen;
    if (moved) {
        changed_.disconnect();
        g_file_monitor_cancel(monitor_.get());
        Monitor fresh = monitor(path_, changed_);
        if (static_cast<bool>(fresh)) {
            monitor_ = std::move(fresh);
        }
    }
    const std::string end = seen.end != path_ ? seen.end : std::string();
    if (moved || end != end_) {
        end_changed_.disconnect();
        end_monitor_ = end.empty() ? Monitor() : monitor(end, end_changed_);
        end_ = static_cast<bool>(end_monitor_) ? end : std::string();
    }
    if (news && (polled || moved)) {
        on_event();
    }
}

void FileWatcher::poll() {
    poll_.start(poll_ms_, [this] { poll(); });
    if (!looking_) {
        start_look(true);
    }
}

void FileWatcher::stop() {
    timer_->stop();
    poll_.stop();
    waiting_since_ms_ = 0;
    changed_.disconnect();
    if (static_cast<bool>(monitor_)) {
        g_file_monitor_cancel(monitor_.get());
    }
    monitor_ = Monitor();
    path_.clear();
    looks_.reset();
    looking_ = false;
    seen_.reset();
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
        start_look(false);
        look_();
    });
}

} // namespace vermilion::ui
