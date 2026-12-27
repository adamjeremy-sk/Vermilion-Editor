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
constexpr unsigned kLaterMs = 1500; // the widgets of the tab and the colours go after the text

} // namespace

void text_goes(std::uint64_t characters) {
#ifdef __GLIBC__
    static GlibTimer later;
    if (characters >= kWorthIt) {
        later.start(kLaterMs, [] { malloc_trim(0); });
    }
#else
    (void)characters;
#endif
}

} // namespace vermilion
