// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Which running program a recovery copy belongs to: a name in the copy's id, and a locked file.

#pragma once

#include <mutex>
#include <string>
#include <string_view>

#include "core/recovery_store.h"

namespace vermilion {

// The marks of the programs that run: "<prefix><owner>", an empty file beside the copies, locked
// (flock) for as long as its program lives. The system takes the lock away however it ends.
inline constexpr std::string_view kRecoveryRunPrefix = ".run-";

// The owner in an id made by RecoveryRun::new_id(): "r" and twelve hexadecimal digits before the
// first "-". Empty for any other id, as every one before 0.9.1 (a UUID has no "r").
std::string_view recovery_owner(std::string_view id);

// Two of these programs can run for one person: a login at the computer and one over SSH, each
// with a session bus of its own. Until 0.9.0 the second one offered the copies that the first one
// was still making, took them over and deleted them. Now a copy names its program, and nobody but
// that program touches it while it runs. Any thread.
class RecoveryRun {
public:
    // Nothing is made on the disk until hold().
    explicit RecoveryRun(const RecoveryStore& store);
    // Deletes the mark, if one was made.
    ~RecoveryRun();

    RecoveryRun(const RecoveryRun&) = delete;
    RecoveryRun& operator=(const RecoveryRun&) = delete;

    // An id for a new copy of this program.
    std::string new_id() const;

    // Makes the mark and locks it; called before every copy that is written, and does nothing once
    // that is done. Best effort: on a disk that knows no locks the copies are as they were before.
    void hold();

    // Takes over a copy whose program has ended: it gets an id of this one. Empty when the copy is
    // not there any more, so another program was first; `id` itself when it cannot be renamed.
    std::string claim(const std::string& id);

private:
    const RecoveryStore store_; // a copy: the run can outlive the one it was given
    std::string owner_;
    std::mutex mutex_; // of fd_
    int fd_ = -1;      // the mark, open and locked
};

} // namespace vermilion
