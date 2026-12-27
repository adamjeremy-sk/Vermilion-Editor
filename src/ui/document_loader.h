// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Puts one file's bytes, already read, into a text buffer bit by bit, reporting progress and the
// end.

#pragma once

#include <gtk/gtk.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "core/text_codec.h"
#include "core/text_format.h"

namespace vermilion::ui {

class DocumentLoader {
public:
    enum class Outcome {
        Loaded,
        LoadedWithInvalidBytes, // some bytes are shown as escapes; the document must not be saved
    };

    struct Callbacks {
        std::function<void(int)> progress; // percent loaded, only when it changes
        // Runs once; never after this object is gone. It may destroy this object.
        std::function<void(Outcome)> finished;
    };

    // Starts loading `bytes`, the contents of a file, at the end of `buffer`, a few milliseconds'
    // worth in each turn of the main loop: the file itself is never opened, so the text is exactly
    // these bytes (F1) and nothing put in the file's place can hold the load up (F2). The progress
    // is the share of the text that is in, told every progress_ms at most. The buffer gets the text
    // with LF alone and without a byte-order mark (core/text_codec.h); what stood in the bytes
    // instead is in read(). Bytes that are not valid in `encoding` are shown as escapes
    // (core/invalid_text.h), marked as wrong. A null `bytes` loads as empty. buffer must outlive
    // this object (borrowed). Destroying the object stops the load; no callback runs afterwards.
    // Tests pass a shorter progress_ms.
    DocumentLoader(GtkTextBuffer* buffer, std::shared_ptr<const std::string> bytes,
                   TextEncoding encoding, Callbacks callbacks, unsigned progress_ms = kProgressMs);
    ~DocumentLoader();

    // The text that is loaded, and what of the file's format does not stand in it.
    const EditorText& read() const { return read_; }

    // How often the progress of a load is told, in milliseconds.
    static constexpr unsigned kProgressMs = 100;

    DocumentLoader(const DocumentLoader&) = delete;
    DocumentLoader& operator=(const DocumentLoader&) = delete;

private:
    static gboolean on_turn(gpointer data);
    void insert_slice();
    void insert_escapes(std::string_view text, GtkTextIter* at);
    void report();

    GtkTextBuffer* buffer_; // borrowed
    Callbacks callbacks_;
    EditorText read_;
    std::size_t done_ = 0;     // of the text's bytes
    std::size_t part_end_ = 0; // up to here they are characters, or bytes that are none
    bool part_valid_ = true;
    bool invalid_ = false;
    std::int64_t progress_us_;
    std::int64_t told_us_; // when the progress was told last
    int percent_ = -1;
    guint source_ = 0;
};

} // namespace vermilion::ui
