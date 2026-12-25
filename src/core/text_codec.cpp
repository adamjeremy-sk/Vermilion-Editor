// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// text_for_editor() and bytes_for_file(): one place that decides what a file's bytes mean.

#include "core/text_codec.h"

#include <glib.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <utility>

#include "core/invalid_text.h"
#include "core/translate.h"

namespace vermilion {

namespace {

// UTF-8 of `bytes`; what cannot be converted stays as bytes that UTF-8 forbids.
std::string to_utf8(std::string_view bytes, TextEncoding encoding) {
    if (std::optional<std::string> marked = text_with_invalid_parts(bytes, encoding)) {
        return std::move(*marked);
    }
    const bool wide = encoding == TextEncoding::Utf16Le || encoding == TextEncoding::Utf16Be;
    const bool odd = wide && bytes.size() % 2 != 0; // half a unit at the end
    const std::string_view whole = odd ? bytes.substr(0, bytes.size() - 1) : bytes;
    gsize written = 0;
    char* raw = g_convert(whole.data(), static_cast<gssize>(whole.size()), "UTF-8",
                          charset_name(encoding), nullptr, &written, nullptr);
    if (raw == nullptr) {
        return std::string(bytes);
    }
    const std::unique_ptr<char, decltype(&g_free)> converted(raw, &g_free);
    std::string text(raw, written);
    if (odd) {
        text.push_back('\xFF'); // never valid, whatever the half unit was
    }
    return text;
}

LineEndingCounts count_endings(std::string_view text) {
    LineEndingCounts counts;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n') {
            ++counts.lf;
        } else if (text[i] == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') {
                ++counts.crlf;
                ++i;
            } else {
                ++counts.cr;
            }
        }
    }
    return counts;
}

const char* line_end(LineEnding ending) {
    switch (ending) {
    case LineEnding::CrLf:
        return "\r\n";
    case LineEnding::Cr:
        return "\r";
    case LineEnding::Lf:
        break;
    }
    return "\n";
}

// Appends `text` with `end` for every line ending.
void append_with_endings(std::string& out, std::string_view text, std::string_view end) {
    if (end == "\n" && text.find('\r') == std::string_view::npos) {
        out.append(text);
        return;
    }
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c != '\r' && c != '\n') {
            out.push_back(c);
            continue;
        }
        out.append(end);
        if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') {
            ++i;
        }
    }
}

// The first tag character (U+E0000 to U+E007F) of UTF-8 text: iconv leaves them out of an encoding
// that does not have them without a word.
std::size_t tag_character(std::string_view text) {
    std::size_t at = text.find("\xF3\xA0");
    while (at != std::string_view::npos) {
        if (at + 2 < text.size() && (text[at + 2] == '\x80' || text[at + 2] == '\x81')) {
            return at;
        }
        at = text.find("\xF3\xA0", at + 1);
    }
    return std::string_view::npos;
}

bool holds_all(TextEncoding encoding) {
    return encoding == TextEncoding::Utf8 || encoding == TextEncoding::Utf16Le ||
           encoding == TextEncoding::Utf16Be;
}

// Whether the encoding holds this character: UTF-8 and UTF-16 hold them all.
bool holds(const std::string& character, TextEncoding encoding) {
    if (!holds_all(encoding) && tag_character(character) == 0) {
        return false;
    }
    gsize written = 0;
    char* raw = g_convert(character.data(), static_cast<gssize>(character.size()),
                          charset_name(encoding), "UTF-8", nullptr, &written, nullptr);
    const std::unique_ptr<char, decltype(&g_free)> converted(raw, &g_free);
    return raw != nullptr;
}

// Names the first character of `text` that `format` cannot hold.
Error cannot_hold(const std::string& text, const TextFormat& format) {
    std::uint64_t line = 1;
    const char* at = text.data();
    const char* const end = at + text.size();
    while (at < end) {
        const char* const next = g_utf8_next_char(at);
        const std::string character(at, static_cast<std::size_t>(next - at));
        if (static_cast<unsigned char>(*at) >= 0x80 && !holds(character, format.encoding)) {
            const gunichar code = g_utf8_get_char(at);
            char number[16];
            std::snprintf(number, sizeof number, "U+%04X", static_cast<unsigned>(code));
            const bool seen = g_unichar_isgraph(code) != FALSE;
            return Error{fill(tr("Line {line} has the character “{character}”, which {encoding} "
                                 "does not have. The file was not changed."),
                              {{"line", std::to_string(line)},
                               {"character", seen ? character : std::string(number)},
                               {"encoding", encoding_label(format)}})};
        }
        if (*at == '\n' || (*at == '\r' && (next == end || *next != '\n'))) {
            ++line;
        }
        at = next;
    }
    return Error{fill(tr("The text cannot be written as {encoding}. The file was not changed."),
                      {{"encoding", encoding_label(format)}})};
}

} // namespace

std::string lf_endings(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    append_with_endings(out, text, "\n");
    return out;
}

EditorText text_for_editor(std::shared_ptr<const std::string> bytes, TextEncoding encoding) {
    EditorText result;
    if (!bytes) {
        bytes = std::make_shared<const std::string>();
    }
    if (encoding != TextEncoding::Utf8) {
        bytes = std::make_shared<const std::string>(to_utf8(*bytes, encoding));
    }
    std::string_view text = *bytes;
    result.bom = text.substr(0, kUtf8Mark.size()) == kUtf8Mark;
    if (result.bom) {
        text.remove_prefix(kUtf8Mark.size());
    }
    result.endings = count_endings(text);
    if (!result.bom && result.endings.cr == 0 && result.endings.crlf == 0) {
        result.verbatim = encoding == TextEncoding::Utf8;
        result.text = std::move(bytes);
        return result;
    }
    result.text = std::make_shared<const std::string>(lf_endings(text));
    return result;
}

Result<std::string> bytes_for_file(std::string_view text, const TextFormat& format) {
    std::string utf8;
    utf8.reserve(text.size() + kUtf8Mark.size() + text.size() / 32);
    if (format.bom) {
        utf8.append(kUtf8Mark);
    }
    append_with_endings(utf8, text, line_end(format.line_ending));
    if (format.encoding == TextEncoding::Utf8) {
        return Result<std::string>::ok(std::move(utf8));
    }
    if (!holds_all(format.encoding) && tag_character(text) != std::string_view::npos) {
        return Result<std::string>::err(cannot_hold(std::string(text), format));
    }
    gsize written = 0;
    char* raw = g_convert(utf8.data(), static_cast<gssize>(utf8.size()),
                          charset_name(format.encoding), "UTF-8", nullptr, &written, nullptr);
    if (raw == nullptr) {
        return Result<std::string>::err(cannot_hold(std::string(text), format));
    }
    const std::unique_ptr<char, decltype(&g_free)> converted(raw, &g_free);
    return Result<std::string>::ok(std::string(raw, written));
}

} // namespace vermilion
