// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// LanguagePattern over PCRE2, with its just-in-time compiler where there is one.

#include "core/language_pattern.h"

#define PCRE2_CODE_UNIT_WIDTH 8
#include <glib.h>
#include <pcre2.h>

#include <algorithm>
#include <cstdint>
#include <utility>

namespace vermilion {

namespace {

// What a match may take: a pattern that finds nothing in a long line can need any amount of work.
// What GtkSourceView gives a match, so that the same ones are given up.
constexpr std::uint32_t kMatchLimit = 10000000;
constexpr std::uint32_t kStrangeMatchLimit = 100000;
constexpr std::uint32_t kStrangeHeapKb = 16384;
// In a line longer than kShort a search looks at a part at a time for the start of a match, and at
// the clock in between: where each start is tried up to the end of a long line, one search can take
// many seconds. The parts double as long as they take less than kPartUs.
constexpr std::size_t kShort = 1024;
constexpr std::size_t kPartMin = 32;
constexpr std::int64_t kPartUs = 5000;
constexpr std::size_t kStackMin = 32768;
constexpr std::size_t kStackMax = 524288;

template <auto free>
struct Free {
    template <typename T>
    void operator()(T* one) const {
        free(one);
    }
};

using MatchContext = std::unique_ptr<pcre2_match_context, Free<pcre2_match_context_free>>;
using JitStack = std::unique_ptr<pcre2_jit_stack, Free<pcre2_jit_stack_free>>;

// The limits of every match, and the stack that the matches share: there is only one at a time.
pcre2_match_context* match_context() {
    static const JitStack stack(pcre2_jit_stack_create(kStackMin, kStackMax, nullptr));
    static const MatchContext context = [] {
        MatchContext made(pcre2_match_context_create(nullptr));
        pcre2_set_match_limit(made.get(), kMatchLimit);
        pcre2_jit_stack_assign(made.get(), nullptr, stack.get());
        return made;
    }();
    return context.get();
}

pcre2_match_context* strange_match_context() {
    static const MatchContext context = [] {
        MatchContext made(pcre2_match_context_create(nullptr));
        pcre2_set_match_limit(made.get(), kStrangeMatchLimit);
        pcre2_set_heap_limit(made.get(), kStrangeHeapKb);
        return made;
    }();
    return context.get();
}

// \C is a single byte, which would cut a character in two.
bool has_single_byte(std::string_view text) {
    for (std::size_t i = 0; i + 1 < text.size(); ++i) {
        if (text[i] == '\\') {
            if (text[i + 1] == 'C') {
                return true;
            }
            ++i;
        }
    }
    return false;
}

std::string escaped(std::string_view text) {
    std::string out;
    for (const char c : text) {
        const bool plain = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                           (c >= 'A' && c <= 'Z') || c == '_' ||
                           static_cast<unsigned char>(c) >= 0x80U;
        if (!plain) {
            out += '\\';
        }
        out += c;
    }
    return out;
}

} // namespace

struct LanguagePattern::Compiled {
    std::unique_ptr<pcre2_code, Free<pcre2_code_free>> code;
    std::unique_ptr<pcre2_match_data, Free<pcre2_match_data_free>> match;
    bool jit = false;
    bool anchored = false;
    pcre2_match_context* context = nullptr; // one of the two
    int groups = 0;                         // of the last match, the whole of it counted
    mutable std::string_view line;          // that it was in
};

LanguagePattern::LanguagePattern(std::string text)
    : text_(std::move(text)), compiled_(std::make_unique<Compiled>()) {}

LanguagePattern::~LanguagePattern() = default;

Result<std::shared_ptr<const LanguagePattern>> LanguagePattern::make(std::string text,
                                                                     bool anchored, bool trusted) {
    using Made = Result<std::shared_ptr<const LanguagePattern>>;
    if (text.size() > kLongest) {
        return Made::err(Error{"a pattern is too long"});
    }
    if (has_single_byte(text)) {
        return Made::err(Error{"\\C is not supported: " + text});
    }
    const std::unique_ptr<pcre2_compile_context, Free<pcre2_compile_context_free>> how(
        pcre2_compile_context_create(nullptr));
    pcre2_set_newline(how.get(), PCRE2_NEWLINE_LF);
    pcre2_set_bsr(how.get(), PCRE2_BSR_UNICODE);
    std::shared_ptr<LanguagePattern> made(new LanguagePattern(std::move(text)));
    int error = 0;
    PCRE2_SIZE where = 0;
    // The last two as GtkSourceView has them: "[]" is a class with nothing in it.
    std::uint32_t flags =
        PCRE2_UTF | PCRE2_UCP | PCRE2_NO_UTF_CHECK | PCRE2_ALLOW_EMPTY_CLASS | PCRE2_ALT_BSUX;
    flags |= anchored ? PCRE2_ANCHORED : PCRE2_USE_OFFSET_LIMIT;
    flags |= trusted ? 0U : PCRE2_NEVER_BACKSLASH_C;
    made->compiled_->anchored = anchored;
    made->compiled_->context = trusted ? match_context() : strange_match_context();
    made->compiled_->code.reset(pcre2_compile(reinterpret_cast<PCRE2_SPTR>(made->text_.data()),
                                              made->text_.size(), flags, &error, &where,
                                              how.get()));
    if (made->compiled_->code == nullptr) {
        PCRE2_UCHAR message[256];
        pcre2_get_error_message(error, message, sizeof message);
        return Made::err(Error{std::string(reinterpret_cast<const char*>(message)) + " at " +
                               std::to_string(where) + " of " + made->text_});
    }
    made->compiled_->match.reset(
        pcre2_match_data_create_from_pattern(made->compiled_->code.get(), nullptr));
    made->compiled_->jit =
        trusted && pcre2_jit_compile(made->compiled_->code.get(), PCRE2_JIT_COMPLETE) == 0;
    return Made::ok(std::move(made));
}

// A search part by part; each sees the whole line, so the parts change nothing.
int LanguagePattern::search(std::string_view line, std::size_t from, std::int64_t until) const {
    int found = PCRE2_ERROR_NOMATCH;
    std::size_t part = kPartMin;
    while (found == PCRE2_ERROR_NOMATCH && from <= line.size()) {
        std::size_t end = line.size();
        if (end - from > part) {
            end = from + part;
            while ((static_cast<unsigned char>(line[end]) & 0xC0U) == 0x80U) {
                ++end; // no part starts inside a character
            }
        }
        const bool last = end == line.size();
        pcre2_set_offset_limit(compiled_->context, last ? PCRE2_UNSET : end - 1);
        const std::int64_t before = g_get_monotonic_time();
        found = pcre2_match(compiled_->code.get(), reinterpret_cast<PCRE2_SPTR>(line.data()),
                            line.size(), from, PCRE2_NO_UTF_CHECK, compiled_->match.get(),
                            compiled_->context);
        const std::int64_t now = g_get_monotonic_time();
        if (now > until && !last && found == PCRE2_ERROR_NOMATCH) {
            found = PCRE2_ERROR_MATCHLIMIT;
        }
        if (last) {
            break;
        }
        part = now - before < kPartUs ? part * 2 : std::max(part / 2, kPartMin);
        from = end;
    }
    pcre2_set_offset_limit(compiled_->context, PCRE2_UNSET);
    return found;
}

bool LanguagePattern::match(std::string_view line, std::size_t from, std::int64_t until) const {
    const auto* subject = reinterpret_cast<PCRE2_SPTR>(line.data());
    compiled_->line = line;
    if (!compiled_->anchored && line.size() - from > kShort) {
        compiled_->groups = search(line, from, until);
    } else if (compiled_->jit) {
        compiled_->groups = pcre2_jit_match(compiled_->code.get(), subject, line.size(), from, 0,
                                            compiled_->match.get(), compiled_->context);
    } else {
        compiled_->groups =
            pcre2_match(compiled_->code.get(), subject, line.size(), from, PCRE2_NO_UTF_CHECK,
                        compiled_->match.get(), compiled_->context);
    }
    return compiled_->groups > 0;
}

bool LanguagePattern::gave_up() const {
    return compiled_->groups < 0 && compiled_->groups != PCRE2_ERROR_NOMATCH;
}

std::size_t LanguagePattern::start(int group) const {
    if (group < 0 || group >= compiled_->groups) {
        return kNone;
    }
    const PCRE2_SIZE at =
        pcre2_get_ovector_pointer(compiled_->match.get())[2 * static_cast<std::size_t>(group)];
    return at == PCRE2_UNSET ? kNone : at;
}

std::size_t LanguagePattern::end(int group) const {
    if (group < 0 || group >= compiled_->groups) {
        return kNone;
    }
    const PCRE2_SIZE at =
        pcre2_get_ovector_pointer(compiled_->match.get())[2 * static_cast<std::size_t>(group) + 1];
    return at == PCRE2_UNSET ? kNone : at;
}

std::string LanguagePattern::matched(std::size_t from, std::size_t to) const {
    return std::string(compiled_->line.substr(from, to - from));
}

int LanguagePattern::group(const std::string& name) const {
    const int number = pcre2_substring_number_from_name(compiled_->code.get(),
                                                        reinterpret_cast<PCRE2_SPTR>(name.c_str()));
    return number > 0 ? number : -1;
}

bool next_part(std::string_view text, std::size_t from, PatternPart* part) {
    // An even number of backslashes before it stands for themselves and leaves \%{ whole.
    for (std::size_t i = from; i + 2 < text.size(); ++i) {
        if (text[i] != '\\') {
            continue;
        }
        if (text[i + 1] == '%' && text[i + 2] == '{') {
            const std::size_t close = text.find('}', i + 3);
            if (close == std::string_view::npos) {
                return false;
            }
            *part = {i, close + 1, std::string(text.substr(i + 3, close - i - 3))};
            return true;
        }
        ++i;
    }
    return false;
}

namespace {

constexpr std::string_view kAtStart = "@start";

bool names_start(const PatternPart& part) {
    return part.inside.size() >= kAtStart.size() &&
           part.inside.compare(part.inside.size() - kAtStart.size(), kAtStart.size(), kAtStart) ==
               0;
}

} // namespace

bool needs_start(std::string_view text) {
    PatternPart part;
    for (std::size_t at = 0; next_part(text, at, &part); at = part.end) {
        if (names_start(part)) {
            return true;
        }
    }
    return false;
}

std::string with_start(std::string_view text,
                       const std::function<std::string(const std::string&)>& group) {
    std::string out;
    PatternPart part;
    std::size_t at = 0;
    while (out.size() <= LanguagePattern::kLongest && next_part(text, at, &part)) {
        if (names_start(part)) {
            out.append(text.substr(at, part.begin - at));
            out += escaped(group(part.inside.substr(0, part.inside.size() - kAtStart.size())));
        } else {
            out.append(text.substr(at, part.end - at));
        }
        at = part.end;
    }
    return out.append(text.substr(at));
}

} // namespace vermilion
