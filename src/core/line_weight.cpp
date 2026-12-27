// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// heaviest_line(): counts the pieces, the tabs and the accents of each long line.

#include "core/line_weight.h"

#include <glib.h>

#include <algorithm>
#include <cstddef>

#include "core/text_codec.h"
#include "core/text_lines.h"

namespace vermilion {

namespace {

constexpr std::uint64_t kPiece = 25;
constexpr std::uint64_t kTab = 30;
constexpr std::uint64_t kPiledAccent = 5;
constexpr std::uint64_t kFewAccents = 16;
constexpr std::uint64_t kUnsafeToBreak = 4;

// What stands in for the script of characters that belong to none, but have a font of their own.
constexpr int kEmoji = -1;
constexpr int kMathLetter = -2;
constexpr int kNumberFromTheRight = -3;

// Japanese goes from one of these to the other in every word, and one font has them all, so it is
// one piece.
int piece_script(GUnicodeScript script) {
    switch (script) {
    case G_UNICODE_SCRIPT_HIRAGANA:
    case G_UNICODE_SCRIPT_KATAKANA:
    case G_UNICODE_SCRIPT_BOPOMOFO:
        return G_UNICODE_SCRIPT_HAN;
    default:
        return script;
    }
}

bool right_to_left(int script) {
    return script == G_UNICODE_SCRIPT_ARABIC || script == G_UNICODE_SCRIPT_HEBREW ||
           script == G_UNICODE_SCRIPT_SYRIAC || script == G_UNICODE_SCRIPT_THAANA ||
           script == G_UNICODE_SCRIPT_NKO;
}

class Weigher {
public:
    void add(gunichar c) {
        ++length_;
        if (c == '\t') {
            weight_ += kTab;
            accents_ = 0;
            return;
        }
        if (c < 0x80) {
            accents_ = 0;
            if (g_ascii_isalpha(static_cast<gchar>(c)) != FALSE) {
                go_to(G_UNICODE_SCRIPT_LATIN);
            } else if (g_ascii_isdigit(static_cast<gchar>(c)) != FALSE &&
                       (right_to_left(script_) || script_ == kNumberFromTheRight)) {
                go_to(kNumberFromTheRight);
            }
            return;
        }
        const GUnicodeScript script = g_unichar_get_script(c);
        if (script == G_UNICODE_SCRIPT_INHERITED || g_unichar_type(c) == G_UNICODE_FORMAT) {
            unsafe_ += kUnsafeToBreak;
            weight_ += ++accents_ > kFewAccents ? kPiledAccent : 0;
            return;
        }
        accents_ = 0;
        if (c >= 0x1F000 && c <= 0x1FAFF) {
            go_to(kEmoji);
        } else if (c >= 0x1D400 && c <= 0x1D7FF) {
            go_to(kMathLetter);
        } else if (script != G_UNICODE_SCRIPT_COMMON) {
            go_to(piece_script(script));
        }
    }

    void end_line(LineWeight& heaviest) {
        heaviest.shown = std::max(heaviest.shown, length_ + weight_);
        heaviest.wrapped = std::max(heaviest.wrapped, length_ + unsafe_);
        *this = Weigher();
    }

private:
    void go_to(int script) {
        // The first piece of a line comes with it.
        weight_ += script != script_ && script_ != G_UNICODE_SCRIPT_COMMON ? kPiece : 0;
        script_ = script;
    }

    std::uint64_t length_ = 0;
    std::uint64_t weight_ = 0;
    std::uint64_t unsafe_ = 0;
    std::uint64_t accents_ = 0; // on the letter before
    int script_ = G_UNICODE_SCRIPT_COMMON;
};

} // namespace

LineWeight heaviest_line(std::string_view utf8) {
    LineWeight heaviest;
    for (std::size_t begin = 0; begin < utf8.size();) {
        const std::size_t end = std::min(utf8.find_first_of("\r\n", begin), utf8.size());
        // A character has at least one byte, so a line with fewer bytes is a light one.
        if (end - begin >= kLightLine) {
            Weigher line;
            const char* const stop = utf8.data() + end;
            for (const char* at = utf8.data() + begin; at < stop;) {
                const gunichar c = g_utf8_get_char_validated(at, stop - at);
                const bool valid = c < static_cast<gunichar>(-2); // see core/invalid_text.h
                line.add(valid ? c : 'x');
                at = valid ? g_utf8_next_char(at) : at + 1;
            }
            line.end_line(heaviest);
        }
        begin = end + 1;
    }
    return heaviest;
}

void weigh_lines(ScanResult& scan) {
    if (scan.longest_line >= kLightLine && !scan.binary) {
        weigh_lines_as(scan, scan.format.encoding);
    }
}

void weigh_lines_as(ScanResult& scan, TextEncoding encoding) {
    if (!scan.bytes) {
        return;
    }
    const EditorText text = text_for_editor(scan.bytes, encoding);
    scan.weight = heaviest_line(*text.text);
    if (encoding != scan.format.encoding) {
        scan.longest_line = longest_line(*text.text);
    }
}

} // namespace vermilion
