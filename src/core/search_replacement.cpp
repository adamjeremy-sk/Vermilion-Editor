// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Checks a replacement text against GLib's syntax and the groups of the pattern.

#include "core/search_replacement.h"

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <glib.h>
#include <memory>
#include <string>

#include "core/open_messages.h"
#include "core/translate.h"

namespace vermilion {

namespace {

std::string group_number_message(long long group, int count) {
    if (count == 0) {
        return fill(tr("The replacement uses group {group}, but the pattern has no groups."),
                    {{"group", std::to_string(group)}});
    }
    return fill(tr_count("The replacement uses group {group}, but the pattern has only {count} "
                         "group.",
                         "The replacement uses group {group}, but the pattern has only {count} "
                         "groups.",
                         static_cast<std::uint64_t>(count)),
                {{"group", std::to_string(group)}, {"count", std::to_string(count)}});
}

std::string group_name_message(const std::string& name) {
    return fill(tr("The replacement names the group “{name}”, but the pattern has no group with "
                   "that name."),
                {{"name", name}});
}

std::string ambiguity() {
    return fill(tr("A backslash followed by two or more digits is ambiguous: use {group} for a "
                   "group, or {character} for a character."),
                {{"group", "\\g<12>"}, {"character", "\\x41"}});
}

bool all_digits(const std::string& text) {
    if (text.empty()) {
        return false;
    }
    for (const char digit : text) {
        if (!std::isdigit(static_cast<unsigned char>(digit))) {
            return false;
        }
    }
    return true;
}

long long group_number(const std::string& digits) {
    long long number = 0;
    for (const char digit : digits) {
        number = number * 10 + (digit - '0');
        if (number > 999999999) {
            return 999999999;
        }
    }
    return number;
}

std::optional<std::string> symbolic_error(const GRegex* regex, int count, const std::string& name) {
    if (all_digits(name)) {
        const long long number = group_number(name);
        if (number > count) {
            return group_number_message(number, count);
        }
        return std::nullopt;
    }
    const int group = g_regex_get_string_number(regex, name.c_str());
    if (group < 0) {
        return group_name_message(name);
    }
    return std::nullopt;
}

// Whether the hexadecimal number at `digits` (41, or {1F600}), which GLib has checked for its form,
// is that of a character that a text can hold. GLib took any: the match was deleted, and what came
// in its place refused, or lost at its NUL.
bool names_a_character(const char* digits) {
    const bool braces = *digits == '{';
    digits += braces ? 1 : 0;
    std::uint32_t number = 0;
    for (int i = 0; g_ascii_isxdigit(digits[i]) && (braces || i < 2); ++i) {
        if (number > 0x10FFFF) {
            return false;
        }
        number = number * 16 + static_cast<std::uint32_t>(g_ascii_xdigit_value(digits[i]));
    }
    return number != 0 && g_unichar_validate(number);
}

std::optional<std::string> references_error(const std::string& replacement, const GRegex* regex) {
    const int count = g_regex_get_capture_count(regex);
    const std::size_t n = replacement.size();
    for (std::size_t i = 0; i < n;) {
        const char c = replacement[i];
        if (c != '\\') {
            i += 1;
            continue;
        }
        if (i + 1 >= n) {
            i += 1;
            continue;
        }
        const char next = replacement[i + 1];
        if (next == 'x') {
            if (!names_a_character(replacement.c_str() + i + 2)) {
                return std::string(tr("The number behind \\x is not one of a character."));
            }
            i += 2;
            continue;
        }
        if (next == 'g') {
            if (i + 2 >= n || replacement[i + 2] != '<') {
                return std::nullopt;
            }
            const std::size_t close = replacement.find('>', i + 3);
            if (close == std::string::npos) {
                return std::nullopt;
            }
            const std::string name = replacement.substr(i + 3, close - (i + 3));
            std::optional<std::string> error = symbolic_error(regex, count, name);
            if (error.has_value()) {
                return error;
            }
            i = close + 1;
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(next))) {
            if (i + 2 < n && std::isdigit(static_cast<unsigned char>(replacement[i + 2]))) {
                return ambiguity();
            }
            const int group = next - '0';
            if (group > count) {
                return group_number_message(group, count);
            }
            i += 2;
            continue;
        }
        i += 2;
    }
    return std::nullopt;
}

} // namespace

std::optional<std::string> replacement_error(const SearchOptions& options,
                                             const std::string& replacement) {
    if (!options.regex || options.text.empty() || pattern_error(options).has_value()) {
        return std::nullopt;
    }

    GError* raw = nullptr;
    if (!g_regex_check_replacement(replacement.c_str(), nullptr, &raw)) {
        std::unique_ptr<GError, decltype(&g_error_free)> error(raw, &g_error_free);
        if (error == nullptr) {
            return std::string(tr("Not a valid replacement."));
        }
        return std::string(error->message);
    }

    SearchOptions alone = options;
    alone.whole_word = false;
    g_autoptr(GRegex) regex = compile_search(alone, nullptr);
    if (regex == nullptr) {
        return std::nullopt;
    }
    return references_error(replacement, regex);
}

} // namespace vermilion
