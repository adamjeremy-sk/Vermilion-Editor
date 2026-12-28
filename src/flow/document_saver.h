// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Writes a document's text to its file on a worker thread and reports how the save ended.

#pragma once

#include <sys/types.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "core/baseline.h"
#include "core/file_save.h"
#include "core/save_watch.h"
#include "core/text_format.h"
#include "flow/background_task.h"

namespace vermilion {

class DocumentSaver {
public:
    enum class Outcome {
        Saved,
        ChangedOnDisk, // the file changed on disk since it was loaded or last saved; nothing
                       // written
        Failed,
        // Failed, and the file may hold a part of the new text and a part of the old one.
        Harmed,
        // The name leads to another file than it did when the document was read; nothing written.
        // The error text is that file. From DocumentFile.
        LeadsElsewhere,
        // The two below come from DocumentFile, which reads the file back before a save counts
        // (LB-49): the document stays edited after them.
        NotKept,     // written, but the file holds something else than the text
        NotReadBack, // written, but the file cannot be read back
    };

    struct Request {
        std::shared_ptr<const std::string> text; // as the editor holds it: UTF-8, LF
        // The file that gets the text: where the document's name leads (file_place() in
        // core/file_place.h), so that a symbolic link stays.
        std::string written;
        TextFormat format; // encoding, byte-order mark, line ending
        // What is known of the file at `written`: when it has changed, the save ends as
        // ChangedOnDisk. None: whatever is there is written over.
        std::optional<Baseline> baseline;
        // The mode of the document's file when it was last seen, for one that is gone.
        std::optional<mode_t> mode;
        // The whole save, of which the write is a part; it goes on until the write has ended.
        std::shared_ptr<SaveUnderWay> under_way;
    };

    struct Callbacks {
        // The file can only be written in place, so a computer that stops in the middle would leave
        // half of it: `go_on` is to be called once the text is safe somewhere else, or cannot be
        // made safe. It may be called after this object is gone.
        std::function<void(std::function<void()> go_on)> before_in_place;
        // Runs once; never after this object is gone. It may destroy this object. The error text
        // when Failed or Harmed.
        std::function<void(Outcome, const std::string&)> finished;
    };

    // Starts the save (core/file_save.h). A text that the encoding cannot hold fails before the
    // file is touched. Destroying the object does not stop the write that has begun.
    DocumentSaver(Request request, Callbacks callbacks);

    // The size and the hash of what the save has written, once it ended as Saved: whoever cannot
    // read the file back still knows it by them.
    const FileStamp& written() const { return stamp_; }

    DocumentSaver(const DocumentSaver&) = delete;
    DocumentSaver& operator=(const DocumentSaver&) = delete;

private:
    void write(bool in_place);
    struct Written {
        FileSaveResult result;
        FileStamp stamp;
    };
    void on_written(const Written& written);
    void finish(Outcome outcome, const std::string& error);

    Request request_;
    Callbacks callbacks_;
    FileStamp stamp_;
    std::int64_t started_ = 0; // g_get_monotonic_time() at the start, for the debug log
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
    BackgroundScope work_; // last member: it goes first
};

} // namespace vermilion
