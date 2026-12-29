// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Memory that a large text has left goes back to the system.

#pragma once

#include <cstdint>

namespace vermilion {

// A text of this many characters is about to go, with its tab. After one that is worth it, or many
// that are together, the C library is asked, once and a little later, to give back what is free: by
// itself glibc returns only the free end of its heap, and a few small blocks near the end kept
// hundreds of megabytes of closed texts, or of the patterns of a language, until the program ended.
// Main loop only.
void text_goes(std::uint64_t characters);

// How often that was done, for the tests.
unsigned times_spare_memory_was_given_back();

} // namespace vermilion
