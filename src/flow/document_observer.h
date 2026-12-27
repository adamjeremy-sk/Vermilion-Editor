// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What the document tabs tell a listener: edits, flags, saves, reloads, file times and closing.

#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include "core/document_list.h"
#include "core/file_place.h"
#include "core/file_stamp.h"

namespace vermilion {

// Implemented by the crash recovery controller (M2.2c STEP 4d). Every call comes from the main
// loop, after DocumentList has been brought up to date. A listener must not add or close a
// document from inside a call.
class DocumentObserver {
public:
    virtual ~DocumentObserver() = default;

    // The text changed (a typed character, a paste, Undo), or its format was
    // marked as changed (Encoding, Line Ending); not while a file loads. chars is the length of
    // the text in characters. The record's modified flag may not have caught up yet.
    virtual void document_edited(DocumentId id, std::uint64_t chars) = 0;

    // The buffer's modified flag changed: also when a load ends, and when Undo reaches the saved
    // text again.
    virtual void document_modified(DocumentId id, bool modified) = 0;

    // A save of the document succeeded: the text on screen is the text in the file.
    virtual void document_saved(DocumentId id) = 0;

    // The document's file is about to be written in place, where a computer that stops in the
    // middle leaves half of it: the text is to be copied at once. go_on is called once, now or
    // later, when the copy is on the disk or cannot be made.
    virtual void document_at_risk(DocumentId id, std::function<void()> go_on) {
        (void)id;
        go_on();
    }

    // The document's text is about to be replaced by a reload (Encoding > Reopen as).
    virtual void document_reloading(DocumentId id) = 0;

    // The file's modified time as read after a load or a save: microseconds since the Unix epoch,
    // or nothing when it could not be read. It arrives a little after the load or save, and never
    // for a document closed meanwhile.
    virtual void document_synced(DocumentId id, std::optional<FileVersion> file_version) = 0;

    // Where the document's file is and its mode, after a load, a save, a look that saw another mode
    // or a recovery. The default does nothing.
    virtual void document_place(DocumentId /*id*/, const FilePlace& /*place*/) {}

    // The document's file was found missing (deleted or moved) and its record is marked
    // deleted_on_disk: its text now exists only in the editor, so it needs a recovery copy. chars
    // is the length of the text in characters.
    virtual void document_deleted_on_disk(DocumentId id, std::uint64_t chars) = 0;

    // The document is about to be closed; its page still exists.
    virtual void document_closing(DocumentId id) = 0;
};

} // namespace vermilion
