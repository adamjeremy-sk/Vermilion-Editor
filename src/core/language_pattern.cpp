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
// In one longer than this a single start can take seconds too. So each has few steps there
// (short_match_context()), and one that needs more begins anew with a look at the clock within it.
// That is several times slower, and needs a copy of the pattern that takes a while to make: only
// the few that ever need it have it.
constexpr std::size_t kWatched = 16384;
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

// The end of the time that the match under way has, for watch(); one at a time, as the stack.
struct Watch {
    std::int64_t until = 0;
    unsigned calls = 0;
    bool strange = false; // the pattern is not trusted: a single part of it can take long
};
Watch& the_watch() {
    static Watch watch;
    return watch;
}

// PCRE2 calls it before every part of a watched pattern that it tries: a single start of a match
// can take any time in a long line, and no limit of PCRE2's counts what one step reads.
int watch(pcre2_callout_block* /*block*/, void* /*data*/) {
    constexpr unsigned kLookEvery = 256;
    Watch& now = the_watch();
    const bool look = now.strange || ++now.calls % kLookEvery == 0;
    return look && g_get_monotonic_time() > now.until ? PCRE2_ERROR_CALLOUT : 0;
}

// The limits of every match, and the stack that the matches share: there is only one at a time.
pcre2_match_context* match_context() {
    static const JitStack stack(pcre2_jit_stack_create(kStackMin, kStackMax, nullptr));
    static const MatchContext context = [] {
        MatchContext made(pcre2_match_context_create(nullptr));
        pcre2_set_match_limit(made.get(), kMatchLimit);
        pcre2_jit_stack_assign(made.get(), nullptr, stack.get());
        pcre2_set_callout(made.get(), &watch, nullptr);
        return made;
    }();
    return context.get();
}

// For one try at one place of a long line of `size` bytes, without the watch: each step may read as
// far as the line goes, so the longer the line, the fewer the steps. A try that needs more begins
// anew under the watch, with the same end.
pcre2_match_context* short_match_context(std::size_t size) {
    constexpr std::size_t kMostRead = 20000000; // steps times bytes: some milliseconds
    constexpr std::size_t kFewest = 50;
    static const JitStack stack(pcre2_jit_stack_create(kStackMin, kStackMax, nullptr));
    static const MatchContext context(pcre2_match_context_create(nullptr));
    pcre2_jit_stack_assign(context.get(), nullptr, stack.get());
    pcre2_set_match_limit(context.get(),
                          static_cast<std::uint32_t>(std::max(kMostRead / size, kFewest)));
    return context.get();
}

pcre2_match_context* strange_match_context() {
    static const MatchContext context = [] {
        MatchContext made(pcre2_match_context_create(nullptr));
        pcre2_set_match_limit(made.get(), kStrangeMatchLimit);
        pcre2_set_heap_limit(made.get(), kStrangeHeapKb);
        pcre2_set_callout(made.get(), &watch, nullptr);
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

// One character of a pattern as it stands in a range, and how many bytes it takes; 0 for none.
std::size_t range_end(std::string_view text, std::size_t at, gunichar* c) {
    if (at >= text.size()) {
        return 0;
    }
    if (text[at] != '\\') {
        *c = g_utf8_get_char_validated(text.data() + at, static_cast<gssize>(text.size() - at));
        return *c < 0x110000 ? static_cast<std::size_t>(g_unichar_to_utf8(*c, nullptr)) : 0;
    }
    const char kind = at + 1 < text.size() ? text[at + 1] : '\0';
    std::size_t from = at + 2;
    std::size_t most = kind == 'u' ? 4 : 2;
    unsigned base = 16;
    if (kind == 'N' && text.substr(from, 3) == "{U+") {
        from += 3;
        most = 8;
    } else if ((kind == 'x' || kind == 'o') && text.substr(from, 1) == "{") {
        from += 1;
        most = 12;
        base = kind == 'o' ? 8 : 16;
    } else if (kind != 'x' && kind != 'u') {
        *c = static_cast<unsigned char>(kind);
        return kind != '\0' ? 2 : 0;
    }
    std::size_t end = from;
    std::uint64_t value = 0;
    for (; end < text.size() && end < from + most && g_ascii_isxdigit(text[end]) != FALSE; ++end) {
        value = value * base + static_cast<unsigned>(g_ascii_xdigit_value(text[end]));
    }
    *c = static_cast<gunichar>(std::min<std::uint64_t>(value, 0x10FFFF));
    return end - at + (end < text.size() && text[end] == '}' ? 1 : 0);
}

// Making a pattern cannot be stopped, and one thing in it takes time out of all proportion: for a
// range of characters without regard to case PCRE2 looks at each of them, a million in some five
// milliseconds. Whether there are more of them than a language can need.
bool too_wide(std::string_view text) {
    constexpr std::uint64_t kMostCharacters = 4000000;
    bool caseless = false;
    for (std::size_t at = text.find("(?"); at != std::string_view::npos && !caseless;
         at = text.find("(?", at + 2)) {
        const std::size_t end = text.find_first_not_of("aimnsxJU^-", at + 2);
        caseless = text.substr(at + 2, end - at - 2).find('i') != std::string_view::npos;
    }
    std::uint64_t characters = 0;
    gunichar before = 0;
    for (std::size_t at = 0; caseless && at < text.size();) {
        gunichar c = 0;
        const std::size_t size = std::max<std::size_t>(range_end(text, at, &c), 1);
        gunichar last = 0;
        if (at > 0 && text[at] == '-' && range_end(text, at + 1, &last) > 0 && last > before) {
            characters += last - before;
        }
        before = c;
        at += size;
    }
    return characters > kMostCharacters;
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
    // The same, with a call of watch() before each of its parts; made when it is needed first.
    std::unique_ptr<pcre2_code, Free<pcre2_code_free>> watched;
    std::uint32_t flags = 0;
    bool trusted = true;
    bool jit = false;
    bool anchored = false;
    pcre2_match_context* context = nullptr; // one of the two
    int groups = 0;                         // of the last match, the whole of it counted
    mutable std::string_view line;          // that it was in
};

LanguagePattern::LanguagePattern(std::string text)
    : text_(std::move(text)), compiled_(std::make_unique<Compiled>()) {}

LanguagePattern::~LanguagePattern() = default;

pcre2_real_code_8* LanguagePattern::compile(std::uint32_t flags, int* error,
                                            std::size_t* where) const {
    const std::unique_ptr<pcre2_compile_context, Free<pcre2_compile_context_free>> how(
        pcre2_compile_context_create(nullptr));
    pcre2_set_newline(how.get(), PCRE2_NEWLINE_LF);
    pcre2_set_bsr(how.get(), PCRE2_BSR_UNICODE);
    return pcre2_compile(reinterpret_cast<PCRE2_SPTR>(text_.data()), text_.size(), flags, error,
                         where, how.get());
}

const pcre2_real_code_8* LanguagePattern::watched() const {
    if (compiled_->watched == nullptr) {
        int error = 0;
        std::size_t where = 0;
        compiled_->watched.reset(compile(compiled_->flags | PCRE2_AUTO_CALLOUT, &error, &where));
        if (compiled_->watched != nullptr && compiled_->trusted) {
            pcre2_jit_compile(compiled_->watched.get(), PCRE2_JIT_COMPLETE);
        }
    }
    return compiled_->watched != nullptr ? compiled_->watched.get() : compiled_->code.get();
}

Result<std::shared_ptr<const LanguagePattern>> LanguagePattern::make(std::string text,
                                                                     bool anchored, bool trusted) {
    using Made = Result<std::shared_ptr<const LanguagePattern>>;
    if (text.size() > kLongest) {
        return Made::err(Error{"a pattern is too long"});
    }
    if (!trusted && too_wide(text)) {
        return Made::err(Error{"a pattern takes too long to read"});
    }
    if (has_single_byte(text)) {
        return Made::err(Error{"\\C is not supported: " + text});
    }
    std::shared_ptr<LanguagePattern> made(new LanguagePattern(std::move(text)));
    int error = 0;
    PCRE2_SIZE where = 0;
    // The last two as GtkSourceView has them: "[]" is a class with nothing in it.
    std::uint32_t flags =
        PCRE2_UTF | PCRE2_UCP | PCRE2_NO_UTF_CHECK | PCRE2_ALLOW_EMPTY_CLASS | PCRE2_ALT_BSUX;
    flags |= anchored ? PCRE2_ANCHORED : PCRE2_USE_OFFSET_LIMIT;
    flags |= trusted ? 0U : PCRE2_NEVER_BACKSLASH_C;
    made->compiled_->anchored = anchored;
    made->compiled_->trusted = trusted;
    made->compiled_->flags = flags;
    made->compiled_->context = trusted ? match_context() : strange_match_context();
    made->compiled_->code.reset(made->compile(flags, &error, &where));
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
int LanguagePattern::search(std::string_view line, std::size_t from, std::int64_t until,
                            bool timed) const {
    const auto* subject = reinterpret_cast<PCRE2_SPTR>(line.data());
    pcre2_match_context* first =
        timed && compiled_->jit ? short_match_context(line.size() - from) : compiled_->context;
    const bool watched_only = timed && !compiled_->jit;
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
        pcre2_set_offset_limit(first, last ? PCRE2_UNSET : end - 1);
        pcre2_set_offset_limit(compiled_->context, last ? PCRE2_UNSET : end - 1);
        const std::int64_t before = g_get_monotonic_time();
        found = pcre2_match(watched_only ? watched() : compiled_->code.get(), subject, line.size(),
                            from, PCRE2_NO_UTF_CHECK, compiled_->match.get(), first);
        if (found == PCRE2_ERROR_MATCHLIMIT && timed && !watched_only) {
            found = pcre2_match(watched(), subject, line.size(), from, PCRE2_NO_UTF_CHECK,
                                compiled_->match.get(), compiled_->context);
        }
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
    const bool is_long = line.size() - from > kShort;
    const bool timed = until != std::numeric_limits<std::int64_t>::max() &&
                       (line.size() - from > kWatched || !compiled_->trusted);
    the_watch().strange = !compiled_->trusted;
    if (!compiled_->anchored && is_long) {
        the_watch().until = until;
        compiled_->groups = search(line, from, until, timed);
    } else if (timed) {
        // A watched copy of a pattern takes a while to make, and few patterns ever need one.
        compiled_->groups =
            compiled_->jit
                ? pcre2_jit_match(compiled_->code.get(), subject, line.size(), from, 0,
                                  compiled_->match.get(), short_match_context(line.size() - from))
                : PCRE2_ERROR_MATCHLIMIT;
        if (compiled_->groups == PCRE2_ERROR_MATCHLIMIT) {
            the_watch().until = until;
            compiled_->groups =
                pcre2_match(watched(), subject, line.size(), from, PCRE2_NO_UTF_CHECK,
                            compiled_->match.get(), compiled_->context);
        }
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
