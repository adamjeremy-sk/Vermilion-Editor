// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Makes a text of one file's bytes, already read, on another thread, and gives it whole.

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/text_codec.h"
#include "core/text_format.h"
#include "flow/background_task.h"
#include "flow/glib_timer.h"
#include "text/text_ranges.h"
#include "text/text_state.h"

namespace vermilion {

// A file's text, ready to be shown.
struct LoadedText {
    TextState text;  // LF alone, without a byte-order mark
    EditorText read; // what of the file's format does not stand in it
    // Where bytes that are not valid in the encoding are shown as escapes (core/invalid_text.h), in
    // order. A document with one must not be saved.
    std::vector<PlaceRange> wrong;
};

// At once, on this thread; nothing when `cancelled` said so. `done` is told how many percent of the
// text are in. A null `bytes` is an empty text.
std::shared_ptr<LoadedText> load_text(std::shared_ptr<const std::string> bytes,
                                      TextEncoding encoding, const CancelCheck& cancelled = nullptr,
                                      const std::function<void(int)>& done = nullptr);
// The same for a file that is read again: what is as in `before` is shared with it.
std::shared_ptr<LoadedText> load_text_again(std::shared_ptr<const std::string> bytes,
                                            TextEncoding encoding, const TextState& before,
                                            const CancelCheck& cancelled = nullptr,
                                            const std::function<void(int)>& done = nullptr);

// The file itself is never opened, so the text is exactly these bytes (F1) and nothing put in the
// file's place can hold the load up (F2). Destroying the object stops the load; no callback runs
// afterwards. Main loop only.
class DocumentLoader {
public:
    struct Callbacks {
        std::function<void(int)> progress; // percent loaded, only when it changes
        // Runs once, never from inside the constructor. It may destroy this object.
        std::function<void(std::shared_ptr<LoadedText>)> finished;
    };

    // `before` is the text that the file had, or an empty one. Tests pass a shorter progress_ms.
    DocumentLoader(std::shared_ptr<const std::string> bytes, TextEncoding encoding,
                   Callbacks callbacks, unsigned progress_ms = kProgressMs,
                   const TextState& before = {});

    // How often the progress of a load is told, in milliseconds.
    static constexpr unsigned kProgressMs = 100;

    DocumentLoader(const DocumentLoader&) = delete;
    DocumentLoader& operator=(const DocumentLoader&) = delete;

private:
    void report();

    Callbacks callbacks_;
    unsigned progress_ms_;
    std::shared_ptr<std::atomic<int>> percent_ = std::make_shared<std::atomic<int>>(0);
    int told_ = 0;
    GlibTimer timer_;
    BackgroundScope scope_; // last member: it goes first
};

} // namespace vermilion
