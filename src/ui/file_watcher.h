// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Watches one file for any change and says "look at it again" once the events have settled.

#pragma once

#include <gio/gio.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "ui/background_task.h"
#include "ui/debounce_timer.h"
#include "ui/gtkx/object_ptr.h"
#include "ui/gtkx/signal.h"

namespace vermilion::ui {

// One GFileMonitor on the file at a path (two for a link), plus a debounce timer. The kind of event
// is never looked at: a write, a touch, a rename over the file, a delete and a move all mean the
// same thing, "look at the file again", and the caller decides from the file's state (see
// core/external_change.h). The monitor keeps working after the file is deleted and created again.
// Main thread only; nothing here touches a widget.
class FileWatcher {
public:
    // The pause after the last event before `look` runs: events come in bursts (a save writes,
    // renames and changes attributes), and one look is enough.
    static constexpr unsigned kDefaultDelayMs = 300;
    // A burst that does not end: a program that writes the file ten times a second was never seen
    // before it stopped.
    static constexpr std::int64_t kLongestWaitMs = 1500;

    // `look` runs from the main loop, once, delay_ms after the last event of a burst,
    // and at the latest kLongestWaitMs after its first. It must not
    // destroy the watcher. `timer` is a GlibTimer in the program and a fake in tests.
    FileWatcher(std::unique_ptr<DebounceTimer> timer, std::function<void()> look,
                unsigned delay_ms = kDefaultDelayMs);

    // Stops watching; a destroyed watcher never calls `look`.
    ~FileWatcher();

    FileWatcher(const FileWatcher&) = delete;
    FileWatcher& operator=(const FileWatcher&) = delete;

    // Watches the file at path (absolute, as the file system names it); the file need not exist.
    // Where it is a symbolic link, the file it leads to is watched too, once a worker thread has
    // found it: a write or a delete there gives the link no event.
    // A path that is already watched is kept as it is. Any other path replaces the watched one, and
    // a look that was waiting for the old path is dropped. An empty path is stop(). When the
    // monitor cannot be created (the system's limit of watches, say) nothing is watched and
    // watching() is false.
    void watch(const std::string& path);

    // Stops watching and drops a look that is waiting; does nothing when nothing is watched.
    void stop();

    bool watching() const { return static_cast<bool>(monitor_); }

    // The path being watched; empty when none.
    const std::string& path() const { return path_; }

private:
    using Monitor = gtkx::ObjectPtr<GFileMonitor>;
    Monitor monitor(const std::string& path, gtkx::SignalConnection& changed);
    void follow_link();
    void on_event();

    std::unique_ptr<DebounceTimer> timer_;
    std::function<void()> look_;
    unsigned delay_ms_;
    std::int64_t waiting_since_ms_ = 0; // the first event that no look has answered
    std::string path_;
    Monitor monitor_;
    gtkx::SignalConnection changed_;
    std::string end_; // where the link at path_ leads; empty when that is no link
    Monitor end_monitor_;
    gtkx::SignalConnection end_changed_;
    std::unique_ptr<BackgroundScope> looks_; // last: an answer after a stop() is dropped
};

} // namespace vermilion::ui
