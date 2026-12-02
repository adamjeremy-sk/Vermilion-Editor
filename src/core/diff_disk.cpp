// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A document against its file on disk: the pane labels, the menu item's rule and the request.

#include "core/diff_disk.h"

#include <utility>

namespace vermilion {

std::string disk_label(std::string_view title) {
    std::string result(kDiskLabelStart);
    result += title;
    return result;
}

std::string editor_label(std::string_view title) {
    std::string result(kEditorLabelStart);
    result += title;
    return result;
}

bool can_compare_with_disk(const DocumentRecord& record) {
    return !record.path.empty() && !record.deleted_on_disk;
}

DiffRequest disk_request(const std::string& path, const DocumentRecord& record, std::string text,
                         std::uint64_t long_line_limit) {
    DiffRequest request;
    request.left.kind = SourceKind::File;
    request.left.path = path;
    request.left.name = std::string(kDiskName);
    request.left.place = std::string(kDiskPlace);
    request.left.syntax_file = path;
    request.right.kind = SourceKind::Text;
    request.right.text = std::move(text);
    request.right.format = record.format;
    request.right.mixed_line_endings = record.mixed_line_endings;
    request.right.name = std::string(kEditorName);
    request.right.place = std::string(kEditorPlace);
    request.right.syntax_file = path;
    request.long_line_limit = long_line_limit;
    return request;
}

} // namespace vermilion
