// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the memory that closed texts give back.

#include <glib.h>
#include <gtest/gtest.h>

#include "flow/spare_memory.h"

namespace {

using vermilion::text_goes;
using vermilion::times_spare_memory_was_given_back;

// How often memory was given back in the next two seconds and a half.
unsigned times_soon() {
    const unsigned before = times_spare_memory_was_given_back();
    const gint64 deadline = g_get_monotonic_time() + 2500000;
    while (g_get_monotonic_time() < deadline) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(1000);
    }
    return times_spare_memory_was_given_back() - before;
}

#ifdef __GLIBC__
TEST(SpareMemoryTest, ManySmallTextsAreWorthAsMuchAsALargeOne) {
    text_goes(100);
    EXPECT_EQ(times_soon(), 0u);
    text_goes(1000000);
    EXPECT_EQ(times_soon(), 1u);
    for (int i = 0; i < 300; ++i) {
        text_goes(100);
    }
    EXPECT_EQ(times_soon(), 1u); // once for all of them
    text_goes(100);
    EXPECT_EQ(times_soon(), 0u); // they do not count twice
}
#endif

} // namespace
