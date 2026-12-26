// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Checks that the text of a regular expression search compiles, and says why when it does not.

#include "core/search_options.h"

#include <glib.h>

#include <memory>
#include <optional>
#include <set>
#include <string>

#include "core/translate.h"

namespace vermilion {

namespace {

// Whether an accent behind the last character would belong to it: behind a letter that was typed
// without one stands another letter. The signs that only choose the look of an emoji are none.
bool ends_in_letter(const std::string& text) {
    const char* last = g_utf8_find_prev_char(text.c_str(), text.c_str() + text.size());
    return last != nullptr && g_unichar_isalpha(g_utf8_get_char(last));
}

std::string plain_pattern(const std::string& text) {
    std::set<std::string> forms = {text};
    for (const GNormalizeMode mode : {G_NORMALIZE_NFC, G_NORMALIZE_NFD}) {
        g_autofree char* form = g_utf8_normalize(text.c_str(), -1, mode);
        forms.insert(form != nullptr ? form : text);
    }
    std::string pattern;
    for (const std::string& form : forms) {
        g_autofree char* escaped =
            g_regex_escape_string(form.c_str(), static_cast<int>(form.size()));
        pattern += pattern.empty() ? "(?:" : "|";
        pattern += escaped;
    }
    pattern += ")";
    return ends_in_letter(text) ? pattern + "(?!\\p{M})" : pattern;
}

// \C finds one byte, which can be a part of a character: such a place is none in a text.
bool finds_bytes(const std::string& pattern) {
    bool quoted = false; // between \Q and \E
    for (std::size_t i = 0; i + 1 < pattern.size(); ++i) {
        if (pattern[i] != '\\') {
            continue;
        }
        const char next = pattern[i + 1];
        if (quoted) {
            quoted = next != 'E';
            continue; // a backslash is a character of its own there
        }
        if (next == 'C') {
            return true;
        }
        quoted = next == 'Q';
        ++i;
    }
    return false;
}

std::optional<std::string> compile_error(const SearchOptions& options) {
    GError* raw = nullptr;
    g_autoptr(GRegex) regex = compile_search(options, &raw);
    if (regex != nullptr) {
        return std::nullopt;
    }
    std::unique_ptr<GError, decltype(&g_error_free)> error(raw, &g_error_free);
    if (error == nullptr) {
        return std::string(tr("Not a valid regular expression."));
    }
    return std::string(error->message);
}

} // namespace

std::string search_pattern(const SearchOptions& options) {
    if (options.regex) {
        return options.whole_word ? "\\b(?:" + options.text + ")\\b" : options.text;
    }
    const std::string pattern = plain_pattern(options.text);
    return options.whole_word ? "(?<!\\w)" + pattern + "(?!\\w)" : pattern;
}

GRegex* compile_search(const SearchOptions& options, GError** error) {
    // Optimized: without that, PCRE2 10.50 leaves out the second of two empty lines for `^` (seen
    // on Arch, 25 December 2026).
    int flags = G_REGEX_MULTILINE | G_REGEX_OPTIMIZE | G_REGEX_NEWLINE_LF;
    if (!options.match_case) {
        flags |= G_REGEX_CASELESS;
    }
    return g_regex_new(search_pattern(options).c_str(), static_cast<GRegexCompileFlags>(flags),
                       G_REGEX_MATCH_DEFAULT, error);
}

std::optional<std::string> pattern_error(const SearchOptions& options) {
    if (options.text.empty()) {
        return std::nullopt;
    }
    if (!options.regex) {
        // Plain text always compiles, unless it is longer than a pattern can be.
        constexpr std::size_t kSurelyFits = 4000;
        return options.text.size() <= kSurelyFits || !compile_error(options)
                   ? std::nullopt
                   : std::optional<std::string>(tr("The text is too long to search for."));
    }
    if (finds_bytes(options.text)) {
        return std::string(tr("\\C is not possible here: it can find a part of a character."));
    }
    SearchOptions alone = options;
    alone.whole_word = false;
    std::optional<std::string> error = compile_error(alone);
    return error || !options.whole_word ? error : compile_error(options);
}

} // namespace vermilion
