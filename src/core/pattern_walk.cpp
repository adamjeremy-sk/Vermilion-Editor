// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// PatternWalk with PCRE2 over one unchanged text, part by part. GLib's GRegex, which uses the same
// library, does not say where a match may start, so that its search cannot be stopped.

#include "core/pattern_walk.h"

#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>

namespace vermilion {

namespace {

// One call of the library looks at so many bytes for the start of a match (the match itself may be
// as long as it wants): a call for the whole text cannot be stopped, and a pattern that finds
// nothing can take minutes for it. While the calls are quick the parts stay at kPart: what each
// start behind them costs is not known, and may be a look at the whole text. Where they are not,
// the number goes on with the time that the calls take, which is to be about kCallUs, or, where
// each call has costs of its own (its first start runs to the end of the text), about twice those:
// smaller parts would only pay them more often.
constexpr std::size_t kPart = 1024;
constexpr std::size_t kPartMin = 16;
constexpr double kQuickUs = 500;
constexpr double kCallUs = 60000;

// What a long match may take beside the program's own stack.
constexpr std::size_t kStackMin = 32768;
constexpr std::size_t kStackMax = 1048576;

// A verb such as (*COMMIT) ends the whole search, and \G is the place where it began.
bool needs_one_call(const std::string& pattern) {
    return pattern.find("(*") != std::string::npos || pattern.find("\\G") != std::string::npos;
}

template <auto free>
struct Free {
    template <typename T>
    void operator()(T* one) const {
        free(one);
    }
};

} // namespace

struct PatternWalk::Engine {
    std::unique_ptr<pcre2_code, Free<pcre2_code_free>> code;
    std::unique_ptr<pcre2_match_data, Free<pcre2_match_data_free>> match;
    std::unique_ptr<pcre2_match_context, Free<pcre2_match_context_free>> context;
    std::unique_ptr<pcre2_jit_stack, Free<pcre2_jit_stack_free>> stack;
};

void PatternWalk::FreeEngine::operator()(Engine* engine) const {
    delete engine; // NOLINT: the unique_ptr's own deleter
}

PatternWalk::PatternWalk(const SearchOptions& options, std::string text, std::size_t from)
    : text_(std::move(text)), options_(options),
      in_parts_(!options.regex || !needs_one_call(options.text)), part_(kPart), from_(from),
      at_(from) {
    end_byte_ = from;
    end_ = static_cast<int>(g_utf8_strlen(text_.data(), static_cast<gssize>(from)));
    const std::unique_ptr<pcre2_compile_context, Free<pcre2_compile_context_free>> how(
        pcre2_compile_context_create(nullptr));
    if (how == nullptr) {
        return;
    }
    // As compile_search() has GLib do it, which has said that the pattern is right.
    pcre2_set_newline(how.get(), PCRE2_NEWLINE_LF);
    pcre2_set_bsr(how.get(), PCRE2_BSR_UNICODE);
    std::uint32_t flags =
        PCRE2_UTF | PCRE2_UCP | PCRE2_MULTILINE | PCRE2_USE_OFFSET_LIMIT | PCRE2_NEVER_BACKSLASH_C;
    if (!options.match_case) {
        flags |= PCRE2_CASELESS;
    }
    const std::string pattern = search_pattern(options);
    int error = 0;
    PCRE2_SIZE where = 0;
    std::unique_ptr<Engine, FreeEngine> engine(new Engine);
    engine->code.reset(pcre2_compile(reinterpret_cast<PCRE2_SPTR>(pattern.data()), pattern.size(),
                                     flags, &error, &where, how.get()));
    if (engine->code == nullptr) {
        return;
    }
    engine->match.reset(pcre2_match_data_create_from_pattern(engine->code.get(), nullptr));
    engine->context.reset(pcre2_match_context_create(nullptr));
    if (engine->match == nullptr || engine->context == nullptr) {
        return;
    }
    if (pcre2_jit_compile(engine->code.get(), PCRE2_JIT_COMPLETE) == 0) {
        engine->stack.reset(pcre2_jit_stack_create(kStackMin, kStackMax, nullptr));
        pcre2_jit_stack_assign(engine->context.get(), nullptr, engine->stack.get());
    }
    engine_ = std::move(engine);
}

std::size_t PatternWalk::next_character(std::size_t at) const {
    return at < text_.size()
               ? at + static_cast<std::size_t>(g_utf8_skip[static_cast<unsigned char>(text_[at])])
               : at + 1;
}

int PatternWalk::call(std::uint32_t flags) const {
    return pcre2_match(engine_->code.get(), reinterpret_cast<PCRE2_SPTR>(text_.data()),
                       text_.size(), at_, PCRE2_NO_UTF_CHECK | flags, engine_->match.get(),
                       engine_->context.get());
}

// The size of the next part, from what this one of `size` bytes and the one before it took.
void PatternWalk::fit_part(double size, double took_us) {
    if (last_size_ > 0 && last_size_ != size) {
        const double each = (took_us - last_took_us_) / (size - last_size_);
        own_us_ = std::max(0.0, took_us - std::max(0.0, each) * size);
    }
    last_size_ = size;
    last_took_us_ = took_us;
    if (took_us < kQuickUs) {
        part_ = std::min(part_ * 2, kPart);
    } else if (took_us < std::max(kCallUs, 2 * own_us_)) {
        part_ *= 2;
    } else if (part_ > kPartMin) {
        part_ /= 2;
    }
}

// The first match from at_ on. Every call sees the whole text, so the parts change nothing.
PatternWalk::Look PatternWalk::search() {
    for (;;) {
        std::size_t end = text_.size();
        if (in_parts_ && end - at_ > part_) {
            end = at_ + part_;
            while ((static_cast<unsigned char>(text_[end]) & 0xC0U) == 0x80U) {
                ++end; // no part starts inside a character
            }
        }
        pcre2_set_offset_limit(engine_->context.get(), end == text_.size() ? PCRE2_UNSET : end - 1);
        const std::int64_t before = g_get_monotonic_time();
        int found = call(0);
        if (found == PCRE2_ERROR_JIT_STACKLIMIT) {
            if (in_parts_ && part_ > kPartMin) {
                part_ = kPartMin; // the way around is slow: only for as few starts as can be
                continue;
            }
            found = call(PCRE2_NO_JIT); // slower, with memory from the heap
        }
        if (found >= 0) {
            return Look::Found;
        }
        if (found != PCRE2_ERROR_NOMATCH) {
            return Look::GaveUp;
        }
        if (end == text_.size()) {
            return Look::None;
        }
        fit_part(static_cast<double>(end - at_),
                 static_cast<double>(g_get_monotonic_time() - before));
        at_ = end;
        stopped_ = stop_ && stop_();
        if (stopped_) {
            return Look::Stopped;
        }
    }
}

// Goes on as g_match_info_next() does: behind a match without a character with the next one.
bool PatternWalk::next() {
    stopped_ = false;
    if (engine_ == nullptr || gave_up_) {
        return false;
    }
    std::size_t first = 0;
    std::size_t last = 0;
    bool again = true;
    while (again) {
        if (from_ > text_.size()) {
            return false;
        }
        const Look look = search();
        gave_up_ = look == Look::GaveUp;
        if (look == Look::Stopped || gave_up_) {
            return false;
        }
        // A match never starts before the end of the one before it (a \K in a look ahead can end
        // one before its start: such a match has no place).
        const PCRE2_SIZE* places = pcre2_get_ovector_pointer(engine_->match.get()); // borrowed
        if (look != Look::Found || places[0] < end_byte_ || places[1] < places[0]) {
            from_ = text_.size() + 1;
            return false;
        }
        first = places[0];
        last = places[1];
        found_from_ = at_;
        from_ = from_ != last ? last : next_character(last);
        at_ = from_;
        again = first == last_start_ && last == last_end_;
        last_start_ = first;
        last_end_ = last;
    }
    start_ = end_ + static_cast<int>(g_utf8_strlen(text_.data() + end_byte_,
                                                   static_cast<gssize>(first - end_byte_)));
    end_ = start_ +
           static_cast<int>(g_utf8_strlen(text_.data() + first, static_cast<gssize>(last - first)));
    start_byte_ = first;
    end_byte_ = last;
    return true;
}

// By GLib, whose syntax the replacement has: it finds the same match once more.
std::string PatternWalk::expand(const std::string& replacement) const {
    if (!options_.regex) {
        return replacement;
    }
    if (regex_ == nullptr) {
        regex_.reset(compile_search(options_, nullptr));
    }
    GMatchInfo* match = nullptr;
    if (regex_ != nullptr) {
        g_regex_match_full(regex_.get(), text_.data(), static_cast<gssize>(text_.size()),
                           static_cast<gint>(found_from_), G_REGEX_MATCH_DEFAULT, &match, nullptr);
    }
    const std::unique_ptr<GMatchInfo, Free<g_match_info_free>> found(match);
    g_autofree char* text =
        found != nullptr && g_match_info_matches(found.get())
            ? g_match_info_expand_references(found.get(), replacement.c_str(), nullptr)
            : nullptr;
    return text != nullptr ? std::string(text) : std::string();
}

} // namespace vermilion
