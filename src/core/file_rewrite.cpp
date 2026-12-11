// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Implementation of rewrite_file(): the links followed, the text written, the mode kept.

#include "core/file_rewrite.h"

#include <glib.h>

#include <filesystem>
#include <system_error>
#include <utility>

namespace vermilion {
namespace {

namespace fs = std::filesystem;

// The file that `path` leads to, following at most kMaxLinksFollowed symbolic links.
Result<fs::path> link_target(const std::string& path) {
    std::error_code ec;
    fs::path target(path);
    int followed = 0;
    while (true) {
        const fs::file_status status = fs::symlink_status(target, ec);
        if (!fs::is_symlink(status)) {
            return Result<fs::path>::ok(target);
        }
        if (followed == kMaxLinksFollowed) {
            return Result<fs::path>::err(Error{"Too many levels of symbolic links: " + path});
        }
        const fs::path link = fs::read_symlink(target, ec);
        if (ec) {
            return Result<fs::path>::err(
                Error{"Could not read the link " + target.string() + ": " + ec.message()});
        }
        ec.clear();
        if (link.is_absolute()) {
            target = link;
        } else {
            target = target.parent_path() / link;
        }
        ++followed;
    }
}

} // namespace

Status rewrite_file(const std::string& path, const std::string& contents) {
    std::error_code ec;
    Result<fs::path> found = link_target(path);
    if (!found) {
        return Status::err(found.error());
    }
    const fs::path target = std::move(found).value();
    const fs::file_status status = fs::symlink_status(target, ec);
    const bool exists = status.type() != fs::file_type::not_found;
    if (exists && ec) {
        return Status::err(Error{"Could not read " + target.string() + ": " + ec.message()});
    }
    if (exists && !fs::is_regular_file(status)) {
        return Status::err(Error{target.string() + " is not a regular file"});
    }
    const fs::perms kept = status.permissions() & fs::perms::all;
    const int mode = exists ? static_cast<int>(kept) : 0666;
    g_autoptr(GError) failure = nullptr;
    const GFileSetContentsFlags flags = static_cast<GFileSetContentsFlags>(
        G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_ONLY_EXISTING);
    if (!g_file_set_contents_full(target.c_str(), contents.data(),
                                  static_cast<gssize>(contents.size()), flags, mode, &failure)) {
        return Status::err(Error{failure->message});
    }
    if (exists) {
        // The temporary file was made with `mode` less the umask, so the bits are set back.
        fs::permissions(target, kept, fs::perm_options::replace, ec);
        if (ec) {
            return Status::err(
                Error{"Could not keep the mode of " + target.string() + ": " + ec.message()});
        }
    }
    return ok_status();
}

} // namespace vermilion
