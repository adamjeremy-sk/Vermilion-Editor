// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// file_place(): the links of the name and of its folder followed.

#include "core/file_place.h"

#include <filesystem>
#include <system_error>

#include "core/file_rewrite.h"

namespace vermilion {

Result<std::string> file_place(const std::string& path) {
    Result<std::string> end = link_target(path);
    if (!end) {
        return end;
    }
    const std::filesystem::path file(end.value());
    std::error_code ec;
    const std::filesystem::path folder = std::filesystem::canonical(file.parent_path(), ec);
    return ec ? end : Result<std::string>::ok((folder / file.filename()).string());
}

bool leads_elsewhere(const FilePlace& known, const std::string& target) {
    return !known.target.empty() && !target.empty() && known.target != target;
}

} // namespace vermilion
