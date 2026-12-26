// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Counts the saves that write a file at this moment, so that the program does not end in the
// middle.

#pragma once

#include <atomic>
#include <chrono>
#include <functional>

namespace vermilion {

// One save, from the moment the person asks for it to its end: the looks before the first byte and
// the recovery copy that a write in place waits for belong to it, and each of them can wait for a
// disk that does not answer. The document makes it and shares it with the worker threads; it ends
// with the last of them. A save that ends without written() has not written its file: it failed, or
// its window went before the first byte. Any thread.
class SaveUnderWay {
public:
    SaveUnderWay();
    ~SaveUnderWay();
    SaveUnderWay(const SaveUnderWay&) = delete;
    SaveUnderWay& operator=(const SaveUnderWay&) = delete;

    // The file holds the text.
    void written();

private:
    std::atomic<bool> written_{false};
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
