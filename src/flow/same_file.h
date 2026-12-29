// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Whether a file that is asked for is open already, under whatever name.

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/open_arguments.h"
#include "flow/background_task.h"
#include "flow/glib_timer.h"

namespace vermilion {

// A file is what it is, not what it is called: a link, a path through a linked folder and a second
// hard link lead to the same one. Every way of opening a file that knows its look asks here. One
// question at a time; main loop only.
class SameFile {
public:
    // The open files that may be the one looked at (DocumentList::may_be_same()). May be empty.
    using Candidates = std::function<std::vector<std::string>(const PathLook&)>;
    // The name under which the file is open, or nothing.
    using Done = std::function<void(const std::optional<std::string>&)>;

    // Asks the disk whether the file at `path`, looked at as `look`, is one of the candidates.
    // False when there is nothing to ask: `done` never runs then. Otherwise it runs once, from the
    // main loop, unless this object goes first, which it may do itself. After `limit_ms` the answer
    // is nothing: another file's share may be silent.
    bool ask(const std::string& path, const PathLook& look, const Candidates& candidates,
             unsigned limit_ms, Done done);

    static constexpr unsigned kLimitMs = 1000;

private:
    GlibTimer limit_;
    BackgroundScope work_; // last member: no answer after this object
};

} // namespace vermilion
