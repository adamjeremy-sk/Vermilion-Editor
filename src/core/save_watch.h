// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Counts the saves that write a file at this moment, so that the program does not end in the
// middle.

#pragma once

#include <chrono>
#include <functional>

namespace vermilion {

// One save, from its first byte to its end. save_file() makes one; any thread.
class SaveUnderWay {
public:
    SaveUnderWay();
    ~SaveUnderWay();
    SaveUnderWay(const SaveUnderWay&) = delete;
    SaveUnderWay& operator=(const SaveUnderWay&) = delete;

    // The save has ended, and its file does not hold the text.
    void not_written();
};

bool saves_under_way();

// Work that may only happen once every file is written: recovery copies are deleted then. It is
// done at once when no save is under way, else at the end of the last one, on that one's thread,
// and not at all when a save has not written its file.
void after_saves(std::function<void()> work);

// The program ends: waits until no save is under way, at most `limit`. False when one had not ended
// by then (a share that never answers): what after_saves() was given has not happened, so the
// copies stay for the next start.
bool end_saves(std::chrono::milliseconds limit = std::chrono::seconds(30));

} // namespace vermilion
