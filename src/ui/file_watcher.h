// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Watches one file for any change and says "look at it again" once the events have settled.

#pragma once

#include <gio/gio.h>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "ui/background_task.h"
#include "ui/debounce_timer.h"
#include "ui/glib_timer.h"
#include "ui/gtkx/object_ptr.h"
#include "ui/gtkx/signal.h"

namespace vermilion::ui {

// One GFileMonitor on the file at a path (two for a link), a look now and then, and a debounce
// timer. The kind of event is never looked at: a write, a touch, a rename over the file, a delete
// and a move all mean the same thing, "look at the file again", and the caller decides from the
// file's state (see core/external_change.h). The monitor keeps working after the file is deleted
// and created again. Main thread only; nothing here touches a widget.
class FileWatcher {
public:
    // The pause after the last event before `look` runs: events come in bursts (a save writes,
    // renames and changes attributes), and one look is enough.
    static constexpr unsigned kDefaultDelayMs = 300;
    // A burst that does not end: a program that writes the file ten times a second was never seen
    // before it stopped.
    static constexpr std::int64_t kLongestWaitMs = 1500;
    // How often the file is looked at without an event. There is none on a network share for what
    // another computer writes, nor when a folder or a link on the way to the file changes.
    static constexpr unsigned kPollMs = 5000;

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
    // Where it leads to another file, that is watched too, once a worker thread has found it: a
    // write or a delete there gives the link no event. Every kPollMs a worker thread looks whether
    // the path still leads to the same file with the same state, and the monitors are made anew
    // when it does not.
    // A path that is already watched is kept as it is. Any other path replaces the watched one, and
    // a look that was waiting for the old path is dropped. An empty path is stop(). When the
    // monitor cannot be created (the system's limit of watches, say) nothing is watched and
    // watching() is false.
    void watch(const std::string& path);

    // Stops watching and drops a look that is waiting; does nothing when nothing is watched.
    void stop();

    bool watching() const { return static_cast<bool>(monitor_); }

    // For the tests.
    void set_poll_ms(unsigned ms) { poll_ms_ = ms; }

    // The path being watched; empty when none.
    const std::string& path() const { return path_; }

private:
    using Monitor = gtkx::ObjectPtr<GFileMonitor>;
    // The file that the path leads to, its folder, and its state.
    struct Seen {
        std::string end; // file_place() (core/file_place.h); empty where that says no more
        std::array<std::uint64_t, 4> places{}; // device and inode of the folder and of the file
        std::array<std::int64_t, 5> state{};   // size, and the two times of its last change
    };
    static Seen look_behind(const std::string& path);
    Monitor monitor(const std::string& path, gtkx::SignalConnection& changed);
    void start_look(bool polled);
    void on_seen(const Seen& seen, bool polled);
    void poll();
    void on_event();

    std::unique_ptr<DebounceTimer> timer_;
    std::function<void()> look_;
    unsigned delay_ms_;
    std::int64_t waiting_since_ms_ = 0; // the first event that no look has answered
    std::string path_;
    Monitor monitor_;
    gtkx::SignalConnection changed_;
    std::optional<Seen> seen_; // the latest look; none before the first
    unsigned poll_ms_ = kPollMs;
    GlibTimer poll_;
    bool looking_ = false; // a look has not answered yet (a share that is gone)
    std::string end_;      // the file that end_monitor_ watches, when path_ is not its own name
    Monitor end_monitor_;
    gtkx::SignalConnection end_changed_;
    std::unique_ptr<BackgroundScope> looks_; // last: an answer after a stop() is dropped
};

} // namespace vermilion::ui
