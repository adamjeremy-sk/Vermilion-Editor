// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Asks glibc to trim its heap; another C library sees to that itself.

#include "flow/spare_memory.h"

#include <cstdlib>
#ifdef __GLIBC__
#include <malloc.h>
#endif

#include "flow/glib_timer.h"

namespace vermilion {

namespace {

constexpr std::uint64_t kWorthIt = 200000;
constexpr std::uint64_t kTab = 20000; // what its widgets take beside the text, at the least
constexpr unsigned kLaterMs = 1500;   // the widgets of the tab and the colours go after the text

unsigned asked = 0;

} // namespace

unsigned times_spare_memory_was_given_back() {
    return asked;
}

void text_goes(std::uint64_t characters) {
#ifdef __GLIBC__
    static GlibTimer later;
    static std::uint64_t gone = 0; // since the last time
    gone += characters + kTab;
    if (gone >= kWorthIt) {
        later.start(kLaterMs, [] {
            gone = 0;
            ++asked;
            malloc_trim(0);
        });
    }
#else
    (void)characters;
#endif
}

} // namespace vermilion
