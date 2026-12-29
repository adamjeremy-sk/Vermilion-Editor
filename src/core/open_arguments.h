// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The files named on the command line: what each one is, the questions and refusals, the list.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/encrypted_place.h"

namespace vermilion {

// What a path is on disk. A symbolic link is judged by its target; a link whose target is missing
// is Missing, and so is a name below a file ("a.txt/x"). A failure other than "no such file" (a
// folder that cannot be entered, a link loop) counts as File, so that opening the file reports
// the real error.
enum class PathKind { Missing, File, Directory, Other };

// One look at a path: what it is, the size in bytes of a regular file, and the open encrypted
// project it lies inside (encrypted_place(), core/encrypted_place.h; for a Missing path, the
// project of the nearest folder above it). A path that exists but lies in no project by its
// device gets the project its name lies in (encrypted_place_by_name()), or else the project of the
// folder that holds it, if any: a link inside a project that leads out of it is still a name
// inside it. A path that counts as File because of another failure has no size, and the place of
// its name. It asks the disk once or twice (stat), or once more for each missing level of a
// Missing path, and reads the mount table and a few small files under /sys. A stat waits for as
// long as a network share that does not answer, so the editor looks on a worker thread (LB-25).
struct PathLook {
    PathKind kind = PathKind::Missing;
    std::optional<std::uint64_t> size;
    std::optional<EncryptedPlace> place;
    // Of a regular file: where its name leads (file_place(), core/file_place.h), empty when that
    // cannot be told; and whether it has several names (hard links).
    std::string target = {};
    bool several_names = false;
};

PathLook look_at_path(const std::string& path);

// The first of `others` that names the same file as `path`: through a link, by another name of the
// file (hard link), or by another way to its folder. It asks the disk about each (stat).
std::optional<std::string> same_file_among(const std::string& path,
                                           const std::vector<std::string>& others);

// look_at_path() with what the kernel shows at `kernel`, for the tests, which make a fake one.
PathLook look_at_path_in(const std::string& path, const KernelView& kernel);

// Whether an argument of the command line is an address ("file:///home/me/a.txt",
// "https://..."), and not the name of a file: it begins with a scheme and "://", or with "file:/".
// GIO takes every name that begins with letters and a colon for one ("re: mail.txt"). The disk is
// not asked. A file below a folder named "a:" is reached as "./a://b".
bool is_address(std::string_view argument);

// The absolute path of a file named on the command line, seen from the folder `from`, itself
// absolute; empty when `from` is empty and the name is not absolute. ".." is a step back from where
// a link leads, as for every other command; only then is the disk asked. The name of a folder that
// is not there ("new/") keeps its end.
std::string path_of_argument(const std::string& name, const std::string& from);

// A typed answer to the question about creating a missing file.
enum class Answer { Yes, No, Ask };

// Leading and trailing blanks (space, tab, CR, LF) are ignored, letters are not case-sensitive.
// Empty, "y", "yes": Yes. "n", "no": No. Anything else: Ask (the question is asked again).
// The caller treats the end of input as No; it never calls this function for it.
Answer parse_answer(std::string_view text);

// The texts, with `name` as the user typed it. None ends in a line feed or a full stop, except
// not_local_message.
// missing_prompt:             'NAME' does not exist. Create it? (Y/n)
//   for a link:               'NAME' leads to 'FILE', which does not exist. Create it? (Y/n)
// directory_message:          NAME is a directory, not a file
// not_regular_message:        NAME is not a regular file
// missing_no_terminal_message: NAME does not exist
// not_local_message:          Cannot open NAME: only files on this computer can be opened.
std::string missing_prompt(const std::string& name, const std::string& leads_to = {});
std::string directory_message(const std::string& name);
std::string not_regular_message(const std::string& name);
std::string missing_no_terminal_message(const std::string& name);
std::string not_local_message(const std::string& name);

// One argument of the command line, already resolved by the caller against the launch's working
// folder.
struct ArgumentFile {
    std::string name;                // as typed, for the messages
    std::optional<std::string> path; // the absolute native path; empty when it is not a local file
};

// The argument `name`, whose path GIO gives as `path` (empty for none). An empty name, what an
// unset shell variable leaves, is called ''. A file:// address with the name of another computer
// has no path: GIO passes over the computer and gives a file of this one.
ArgumentFile argument_file(const std::string& name, std::string path);

// A name that does not exist: the caller asks about it and, on yes, creates the file.
struct MissingFile {
    std::string name;
    std::string path;
    std::string leads_to = {}; // the file that would be made, when the name is a link; as shown
    std::string made = {};     // the path of the file that would be made
};

struct OpenRequest {
    std::vector<std::string> paths;    // existing regular files, argument order, each path once
    std::vector<MissingFile> missing;  // names that do not exist, argument order, each path once
    std::vector<std::string> messages; // one refusal per rejected argument, argument order
};

// Sorts the arguments by what was found at their paths: `looks` holds the answer for each argument,
// in order (look_at_path(); the caller asks on worker threads, LB-31), or nothing for one without a
// path or whose disk or network share has not answered yet. Such a silent path goes into `paths`:
// the opener waits for it (FileOpener), and the others open meanwhile. File: into `paths`. Missing:
// into `missing`, unless it lies inside an open encrypted project (PathLook::place): then into
// `paths`, so that it is handed over or refused as an existing file is, and never asked about or
// created. Directory: directory_message(name) into `messages`. Other:
// not_regular_message(name). No path (not a local file): not_local_message(name). A path that
// occurs twice is dealt with once, at its first occurrence; arguments without a path are never
// merged.
OpenRequest make_open_request(const std::vector<ArgumentFile>& arguments,
                              const std::vector<std::optional<PathLook>>& looks);

} // namespace vermilion
