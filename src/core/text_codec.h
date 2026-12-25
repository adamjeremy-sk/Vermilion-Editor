// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Between a file's bytes and the editor's text, which has LF alone and no byte-order mark.

#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "core/result.h"
#include "core/text_format.h"

namespace vermilion {

// U+FEFF, the byte-order mark, in UTF-8.
inline constexpr std::string_view kUtf8Mark = "\xEF\xBB\xBF";

// A file's text as the editor holds it, and what of the file's format does not stand in it.
struct EditorText {
    // UTF-8, every line ending an LF, without the byte-order mark. What is invalid in the encoding
    // stands in it as bytes that UTF-8 forbids (core/invalid_text.h).
    std::shared_ptr<const std::string> text;
    bool bom = false;         // the bytes began with a byte-order mark
    LineEndingCounts endings; // as the bytes had them
    bool verbatim = false;    // the text is the bytes, unchanged
};

// Reads `bytes` (null counts as none) in `encoding`. Bytes that are the text already are shared,
// not copied.
EditorText text_for_editor(std::shared_ptr<const std::string> bytes, TextEncoding encoding);

// The bytes of a file that holds `text` (UTF-8; any CR LF or lone CR in it counts as a line ending)
// in `format`: its byte-order mark, if it has one, its line ending on every line, its encoding. An
// error, which names the first character that the encoding cannot hold and its line, instead of a
// file without it.
Result<std::string> bytes_for_file(std::string_view text, const TextFormat& format);

// A copy of `text` in which every CR LF pair and every lone CR is one LF.
std::string lf_endings(std::string_view text);

} // namespace vermilion
