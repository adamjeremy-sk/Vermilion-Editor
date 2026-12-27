// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The sides and the labels of Rearview Diff and Compare with Clipboard.

#include "core/quick_compare.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "core/diff_job.h"
#include "core/document_list.h"
#include "core/translate.h"

namespace vermilion {

namespace {

// `text` as a side of a comparison, stored as `record` is.
SideSource text_side(const DocumentRecord& record, std::string text, std::string_view name,
                     std::string_view place) {
    SideSource side;
    side.kind = SourceKind::Text;
    side.text = std::move(text);
    side.format = record.format;
    side.mixed_line_endings = record.mixed_line_endings;
    side.name = std::string(name);
    side.place = std::string(place);
    side.syntax_file = record.path;
    return side;
}

void end_as(std::string& text, ComparedPart part) {
    if (text.empty() || part == ComparedPart::Whole) {
        return;
    }
    const bool ends = text.back() == '\n' || text.back() == '\r';
    if (part == ComparedPart::FullLines && !ends) {
        text.push_back('\n');
    } else if (part == ComparedPart::PartOfLine && ends) {
        const bool two = text.size() > 1 && text.compare(text.size() - 2, 2, "\r\n") == 0;
        text.resize(text.size() - (two ? 2 : 1));
    }
}

} // namespace

std::string last_tab_label(std::string_view title) {
    return fill(tr("Last tab: {title}"), {{"title", std::string(title)}});
}

std::string selection_label(std::string_view title) {
    return fill(tr("Selection: {title}"), {{"title", std::string(title)}});
}

DiffRequest last_tab_request(const DocumentRecord& last, std::string last_text,
                             const DocumentRecord& record, std::string text,
                             std::uint64_t long_line_limit) {
    DiffRequest request;
    request.left = text_side(last, std::move(last_text), tr(kLastTabName), tr(kLastTabPlace));
    request.right = text_side(record, std::move(text), tr(kEditorName), tr(kEditorPlace));
    request.long_line_limit = long_line_limit;
    return request;
}

DiffRequest clipboard_request(std::string clipboard, const DocumentRecord& record, std::string text,
                              ComparedPart part, std::uint64_t long_line_limit) {
    const bool selection = part != ComparedPart::Whole;
    end_as(clipboard, part);
    DiffRequest request;
    request.left = text_side(record, std::move(clipboard), tr(kClipboardName), tr(kClipboardPlace));
    request.right =
        text_side(record, std::move(text), selection ? tr(kSelectionName) : tr(kEditorName),
                  selection ? tr(kSelectionPlace) : tr(kEditorPlace));
    request.long_line_limit = long_line_limit;
    return request;
}

} // namespace vermilion
