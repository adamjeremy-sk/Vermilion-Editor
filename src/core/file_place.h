// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Where the name of a file leads, and what a document remembers of that.

#pragma once

#include <sys/types.h>

#include <optional>
#include <string>

#include "core/result.h"

namespace vermilion {

// The file that `path` (absolute) names, by the one name it has without links, "." and "..", also
// when no such file exists: link_target() (core/file_rewrite.h), and the folder without links too.
// A folder that does not exist stays as the path says it. An error is link_target()'s. It may
// block: for a worker thread.
Result<std::string> file_place(const std::string& path);

// What a document remembers of its file beside its stamp (core/file_stamp.h), from every look at
// it. Another user of a shared folder can make a name lead to a file of the person's, so a save
// goes only where the name led when the document was read.
struct FilePlace {
    std::string target; // file_place() then; empty when it is not known
    std::optional<mode_t>
        mode; // the file's type and permission bits, for a save that finds it gone
};

// Whether a save would go to another file than the document's: both are known and differ.
bool leads_elsewhere(const FilePlace& known, const std::string& target);

} // namespace vermilion
