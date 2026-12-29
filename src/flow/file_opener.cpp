// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Looks at the paths, checks each file with a FileProbe and asks before odd files open.

#include "flow/file_opener.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/open_arguments.h"
#include "core/open_messages.h"
#include "core/open_queue.h"
#include "core/recent_files.h"
#include "core/shown_name.h"
#include "core/translate.h"

namespace vermilion {

FileOpener::FileOpener(Callbacks callbacks, Asker asker)
    : callbacks_(std::move(callbacks)), asker_(std::move(asker)) {}

void FileOpener::open_batch(OpenBatch batch) {
    if (!busy()) {
        row_began_us_ = g_get_monotonic_time();
        stretch_began_us_ = row_began_us_;
        stretch_us_ = shortest_stretch_us_;
        row_done_ = 0;
        row_opened_ = 0;
    }
    queue_.push(std::move(batch));
    idle_told_ = false;
    pump();
}

void FileOpener::open_paths(const std::vector<std::string>& paths, bool remember) {
    OpenBatch batch;
    batch.paths = paths;
    batch.remember = remember;
    open_batch(std::move(batch));
}

void FileOpener::open_chosen(const std::vector<std::string>& paths) {
    OpenBatch batch;
    batch.paths = paths;
    batch.chosen = true;
    open_batch(std::move(batch));
}

void FileOpener::set_waits(unsigned order_ms, unsigned silent_ms, unsigned check_ms) {
    order_wait_ms_ = order_ms;
    silent_ms_ = silent_ms;
    check_wait_ms_ = check_ms;
}

const OpenBatch* FileOpener::late() const {
    return turn_ && turn_->late ? turn_->batch.get() : nullptr;
}

bool FileOpener::is_open(const std::string& path) const {
    return callbacks_.is_open && callbacks_.is_open(path);
}

// A file that has a tab needs no look, so a tab whose share has gone silent is still selected at
// once.
void FileOpener::start_looks() {
    while (std::optional<OpenQueue::Look> look = queue_.next_look(g_get_monotonic_time())) {
        if (!look->again && is_open(look->path)) {
            queue_.looked(look->ticket, std::nullopt);
            continue;
        }
        looks_.run<PathLook>(
            [path = look->path, looker = looker_](const CancelCheck&) { return looker(path); },
            [this, ticket = look->ticket](PathLook answer) {
                queue_.looked(ticket, std::move(answer));
                pump();
            },
            BackgroundPriority::Own);
    }
}

void FileOpener::open_on() {
    const std::int64_t now = g_get_monotonic_time();
    if (queue_.answered_waits() && now - stretch_began_us_ >= stretch_us_) {
        breath_.start([this, now] {
            stretch_began_us_ = g_get_monotonic_time();
            note_long_row();
            stretch_us_ = std::clamp((stretch_began_us_ - now) * kStretchPerBreath,
                                     shortest_stretch_us_, kLongestStretchUs);
            if (long_row_) {
                callbacks_.message(opening_message(row_done_, row_done_ + queue_.waiting()));
            }
            pump();
        });
        return;
    }
    pump();
}

// Asked before every file, not only when one waits for a pause: the answers of a slow share come
// one by one, and none ever waits. The first file is in nobody's way.
void FileOpener::note_long_row() {
    const std::int64_t front_us = static_cast<std::int64_t>(front_ms_) * 1000;
    long_row_ =
        long_row_ || (row_opened_ > 0 && g_get_monotonic_time() - row_began_us_ >= front_us);
}

void FileOpener::pump() {
    start_looks();
    if (queue_.busy() || breath_.pending()) {
        set_timers();
        return;
    }
    while (std::optional<OpenTurn> turn = queue_.next()) {
        turn_ = std::move(turn);
        idle_told_ = false;
        note_long_row();
        if (start()) {
            set_timers();
            return;
        }
        turn_.reset();
        queue_.finished();
        ++row_done_;
        start_looks(); // for a file that went back
    }
    set_timers();
    if (queue_.idle() && !idle_told_) {
        idle_told_ = true;
        if (long_row_) {
            callbacks_.message(files_opened_message(row_opened_));
        }
        if (callbacks_.idle) {
            callbacks_.idle();
        }
        long_row_ = false;
        last_of_long_row_.clear();
        last_chosen_.clear();
    }
}

void FileOpener::set_timers() {
    if (!queue_.held_back()) {
        order_wait_.stop();
    } else if (!order_wait_.pending()) {
        order_wait_.start(order_wait_ms_, [this] {
            queue_.go_past();
            pump();
        });
    }
    const std::optional<std::int64_t> oldest = queue_.oldest_look_us();
    if (!oldest) {
        silent_.stop();
    } else { // anew each time: a check that was set aside may be the oldest now
        const std::int64_t past_ms = (g_get_monotonic_time() - *oldest) / 1000;
        const std::int64_t left = static_cast<std::int64_t>(silent_ms_) - past_ms;
        silent_.start(left > 0 ? static_cast<unsigned>(left) : 0, [this] { on_silent(); });
    }
}

void FileOpener::on_silent() {
    const std::int64_t limit_us = static_cast<std::int64_t>(silent_ms_) * 1000;
    const std::vector<std::string> silent = queue_.overdue(g_get_monotonic_time(), limit_us);
    if (silent.empty()) { // the answer came first, and a younger look runs
        set_timers();
        return;
    }
    pump();
    callbacks_.message(waiting_message(silent));
}

bool FileOpener::start() {
    const std::string path = turn_->path;
    const auto aside = asides_.find(turn_->ticket);
    std::optional<Aside> checked;
    if (aside != asides_.end()) {
        checked = std::move(aside->second);
        asides_.erase(aside);
    }
    if (callbacks_.next && !turn_->batch->chosen) {
        callbacks_.next();
    }
    if (turn_->late || long_row_ ? is_open(path) : callbacks_.select_if_open(path)) {
        came(path);
        return false;
    }
    if (checked && checked->result) {
        check_started_us_ = checked->started_us;
        on_checked(*checked->result);
        return true;
    }
    if (turn_->look) {
        const bool asked = same_file_.ask(
            path, *turn_->look, callbacks_.may_be_same, check_wait_ms_,
            [this, path](const std::optional<std::string>& same) { after_same(path, same); });
        return asked || on_looked(path, *turn_->look);
    }
    queue_.look_again(); // its tab was closed since
    return false;
}

// False when its tab has been closed since.
bool FileOpener::show_open(const std::string& path) {
    if (!(turn_->late || long_row_ ? is_open(path) : callbacks_.select_if_open(path))) {
        return false;
    }
    came(path);
    file_done();
    return true;
}

void FileOpener::after_same(const std::string& path, const std::optional<std::string>& same) {
    if (same && show_open(*same)) {
        return;
    }
    const PathLook look = *turn_->look;
    if (!on_looked(path, look)) {
        file_done();
    }
}

void FileOpener::came(const std::string& path) {
    if (long_row_ && turn_ && !turn_->late) {
        last_of_long_row_ = path;
        if (turn_->batch->chosen) {
            last_chosen_ = path;
        }
    }
}

// A file inside an encrypted project goes before anything else, a file over the limit is asked
// about before its check reads it, and a file that could not be measured goes to its check, which
// reports why.
bool FileOpener::on_looked(const std::string& path, const PathLook& look) {
    std::string title = shown_basename(path);
    if (look.place) {
        if (callbacks_.encrypted) {
            callbacks_.encrypted(path, title, *look.place);
        }
        return false;
    }
    if (look.kind != PathKind::File) {
        if (turn_->batch->refused) {
            turn_->batch->refused(path, look.kind);
            return false;
        }
        callbacks_.message(fill(tr("Could not open “{title}”."), {{"title", title}}));
        callbacks_.error(fill(tr("Could not open “{title}”"), {{"title", title}}),
                         recent_gone_message(path, look.kind));
        return false;
    }
    if (look.size && over_large_file_limit(*look.size, large_file_limit_)) {
        OpenQuestion question = large_file_question(title, *look.size);
        callbacks_.message(question.message);
        put_question(question, [this, path, title](int answer) {
            if (answer == 0) {
                begin_check(path, title);
            } else {
                file_done();
            }
        });
        return true;
    }
    begin_check(path, title);
    return true;
}

void FileOpener::begin_check(const std::string& path, const std::string& title) {
    const std::uint64_t ticket = turn_->ticket;
    check_started_us_ = g_get_monotonic_time();
    check_moved_us_ = check_started_us_;
    check_progress_ = 0;
    std::function<void()> first;
    if (check_start_) {
        first = [path, start = check_start_] { start(path); };
    }
    probe_ = std::make_unique<FileProbe>(
        path,
        FileProbe::Callbacks{
            [this, title, ticket](int percent) {
                if (turn_ && turn_->ticket == ticket) {
                    callbacks_.message(checking_message(title, percent));
                }
            },
            [this, ticket](const FileProbe::Result& result) { on_probed(ticket, result); }},
        FileProbe::kProgressMs, std::move(first));
    check_watch_.start(check_wait_ms_, [this] { watch_check(); });
}

void FileOpener::watch_check() {
    const std::int64_t now = g_get_monotonic_time();
    if (probe_->progress() != check_progress_) {
        check_progress_ = probe_->progress();
        check_moved_us_ = now;
    }
    const std::int64_t still_ms = (now - check_moved_us_) / 1000;
    const bool waited = still_ms >= static_cast<std::int64_t>(check_wait_ms_);
    if ((!waited || !queue_.answered_waits()) && still_ms < static_cast<std::int64_t>(silent_ms_)) {
        check_watch_.start(check_wait_ms_, [this] { watch_check(); });
        return;
    }
    asides_.emplace(turn_->ticket, Aside{std::move(probe_), check_started_us_});
    turn_.reset();
    queue_.set_aside(check_moved_us_);
    pump();
}

// Runs from the probe's own callback; destroying the probe is allowed there, so the result is
// copied first.
void FileOpener::on_probed(std::uint64_t ticket, const FileProbe::Result& result) {
    const FileProbe::Result ended = result;
    if (turn_ && turn_->ticket == ticket) {
        check_watch_.stop();
        probe_.reset();
        on_checked(ended);
        return;
    }
    const auto aside = asides_.find(ticket);
    if (aside == asides_.end()) {
        return;
    }
    aside->second.result = ended;
    aside->second.probe.reset();
    PathLook look;
    look.kind = PathKind::File;
    queue_.looked(ticket, look);
    pump();
}

void FileOpener::put_question(const OpenQuestion& question, std::function<void(int)> on_answer) {
    const std::vector<std::string> buttons{tr("Open Anyway"), tr("Cancel")};
    if (!asker_) {
        on_answer(static_cast<int>(buttons.size()) - 1);
        return;
    }
    asker_(question.message, question.detail, buttons, std::move(on_answer));
}

void FileOpener::file_done() {
    turn_.reset();
    queue_.finished();
    ++row_done_;
    open_on();
}

void FileOpener::on_checked(const FileProbe::Result& checked) {
    check_us_ = g_get_monotonic_time() - check_started_us_;
    const std::string file_path = turn_->path;
    const std::string file_title = shown_basename(file_path);
    if (!checked.ok) {
        callbacks_.message(fill(tr("Could not open “{title}”."), {{"title", file_title}}));
        callbacks_.error(fill(tr("Could not open “{title}”"), {{"title", file_title}}),
                         checked.error);
        file_done();
        return;
    }
    OpenWarning warning = open_warning(checked.scan, long_line_limit_);
    if (warning == OpenWarning::None) {
        open_checked(file_path, file_title, checked.scan);
        return;
    }
    OpenQuestion question = open_question(file_title, warning, checked.scan.longest_line);
    callbacks_.message(question.message);
    put_question(question, [this, file_path, file_title, scan = checked.scan](int answer) {
        if (answer == 0) {
            open_checked(file_path, file_title, scan);
        } else {
            file_done();
        }
    });
}

// Once more, now that the file is read: others have opened while a slow disk gave it, one of them
// perhaps this file under another name.
void FileOpener::open_checked(const std::string& path, const std::string& title,
                              const ScanResult& scan) {
    PathLook look;
    look.kind = PathKind::File;
    look.target = scan.target;
    look.several_names = scan.several_names;
    const auto open = [this, path, title, scan](const std::optional<std::string>& same) {
        if (same && show_open(*same)) {
            return;
        }
        ++row_opened_;
        came(path);
        callbacks_.open(path, title, scan, turn_->batch->remember);
        file_done();
    };
    if (!same_file_.ask(path, look, callbacks_.may_be_same, check_wait_ms_, open)) {
        open(std::nullopt);
    }
}

} // namespace vermilion
