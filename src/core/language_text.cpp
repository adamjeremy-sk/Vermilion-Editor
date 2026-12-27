// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// LanguageText: \%{name}, \%[ and \%] put in, and keywords made into one pattern.

#include "core/language_text.h"

#include <glib.h>

#include "core/language_pattern.h"

namespace vermilion {

namespace {

bool is_true(const std::string& value) {
    return g_ascii_strcasecmp(value.c_str(), "true") == 0;
}

std::string trimmed(const std::string& text) {
    constexpr const char* kBlank = " \t\r\n\v\f";
    const std::size_t first = text.find_first_not_of(kBlank);
    return first == std::string::npos
               ? ""
               : text.substr(first, text.find_last_not_of(kBlank) - first + 1);
}

} // namespace

LanguageText::Options LanguageText::options_of(const MarkupNode& node, Options options) {
    if (const std::string* value = node.attribute("case-sensitive"); value != nullptr) {
        options.caseless = !is_true(*value);
    }
    if (const std::string* value = node.attribute("extended"); value != nullptr) {
        options.extended = is_true(*value);
    }
    if (const std::string* value = node.attribute("dupnames"); value != nullptr) {
        options.same_names = is_true(*value);
    }
    return options;
}

void LanguageText::set_word_characters(const std::string& set) {
    word_starts_ = "(?<!" + set + ")(?=" + set + ")";
    word_ends_ = "(?<=" + set + ")(?!" + set + ")";
}

Result<std::string> LanguageText::expand(const std::string& text, const Options& options,
                                         bool grouped) const {
    // First the patterns by name; what they bring along has been expanded already.
    std::string named;
    std::size_t at = 0;
    PatternPart part;
    while (next_part(text, at, &part)) {
        if (part.inside.find('@') != std::string::npos) { // the engine's: \%{1@start}
            named.append(text, at, part.end - at);
        } else {
            std::string id = trimmed(part.inside);
            if (id.find(':') == std::string::npos) {
                id.insert(0, language_ + ":");
            }
            const auto found = named_.find(id);
            if (found == named_.end()) {
                return Result<std::string>::err(Error{"there is no pattern \"" + id + "\""});
            }
            named.append(text, at, part.begin - at);
            named += found->second;
            if (named.size() > LanguagePattern::kLongest) {
                return Result<std::string>::err(Error{"a pattern is too long"});
            }
        }
        at = part.end;
    }
    named.append(text, at, std::string::npos);

    std::string out = grouped ? "(?:(?" : "(?";
    out += options.caseless ? "i" : "";
    out += options.extended ? "x" : "";
    out += options.same_names ? "J" : "";
    if (!options.caseless || !options.extended) {
        out += "-";
        out += options.caseless ? "" : "i";
        out += options.extended ? "" : "x";
    }
    out += ")";
    for (std::size_t i = 0; i < named.size(); ++i) {
        if (out.size() > LanguagePattern::kLongest) {
            return Result<std::string>::err(Error{"a pattern is too long"});
        }
        if (named[i] != '\\' || i + 1 == named.size()) {
            out += named[i];
            continue;
        }
        if (named[i + 1] == '%' && i + 2 < named.size() &&
            (named[i + 2] == '[' || named[i + 2] == ']')) {
            out += named[i + 2] == '[' ? word_starts_ : word_ends_;
            i += 2;
            continue;
        }
        out.append(named, i, 2);
        ++i;
    }
    if (grouped) {
        out += options.extended ? "\n)" : ")"; // the pattern may end in a comment
    }
    return Result<std::string>::ok(std::move(out));
}

Result<LanguageText::Patterns> LanguageText::patterns_of(const MarkupNode& node) const {
    Patterns read;
    std::optional<std::string> before;
    std::optional<std::string> after;
    std::string keywords;
    std::string first_error;
    const auto expanded = [&](const MarkupNode& child) -> std::optional<std::string> {
        Result<std::string> text = expand(child.text, options_of(child, options), false);
        if (!text.is_ok()) {
            first_error = first_error.empty() ? text.error().message : first_error;
            return std::nullopt;
        }
        return std::move(text).value();
    };
    for (const MarkupNode& child : node.children) {
        if (child.name == "match" && !child.text.empty()) {
            read.match = expanded(child);
        } else if (child.name == "start") {
            read.start = expanded(child);
        } else if (child.name == "end") {
            read.end = expanded(child);
        } else if (child.name == "prefix") {
            before = child.text;
        } else if (child.name == "suffix") {
            after = child.text;
        } else if (child.name == "keyword" && !child.text.empty()) {
            keywords += keywords.empty() ? before.value_or(word_starts_) + "(" : "|";
            keywords += child.text;
        }
    }
    if (!keywords.empty()) {
        Result<std::string> text =
            expand(keywords + ")" + after.value_or(word_ends_), options, false);
        if (!text.is_ok()) {
            return Result<Patterns>::err(text.error());
        }
        read.match = std::move(text).value();
    }
    if (!first_error.empty()) {
        return Result<Patterns>::err(Error{first_error});
    }
    return Result<Patterns>::ok(std::move(read));
}

} // namespace vermilion
