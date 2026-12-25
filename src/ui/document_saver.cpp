// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The two attempts of a save: a new file in the old one's place, else the old one written in place.

#include "ui/document_saver.h"

#include <glib.h>

#include <utility>

#include "core/file_stamp.h"
#include "core/log.h"
#include "core/save_watch.h"
#include "core/text_codec.h"

namespace vermilion::ui {

DocumentSaver::DocumentSaver(Request request, Callbacks callbacks)
    : request_(std::move(request)), callbacks_(std::move(callbacks)),
      started_(g_get_monotonic_time()) {
    write(false);
}

// On a thread of its own: a network share may never answer. A write that has begun goes on to its
// end also when this object is gone: the person has asked for it, and a tab or a window that closes
// takes nothing of that back. It counts as under way from here on, not only once the thread runs.
void DocumentSaver::write(bool in_place) {
    work_.run<FileSaveResult>(
        [request = request_, in_place,
         watched = std::make_shared<SaveUnderWay>()](const CancelCheck& /*cancelled*/) mutable {
            // Let go here, on this thread: the closure itself lives until the main loop has taken
            // the result, and at the end of the program that loop runs no more.
            const std::shared_ptr<SaveUnderWay> under_way = std::move(watched);
            const Result<std::string> bytes = bytes_for_file(*request.text, request.format);
            if (!bytes) {
                under_way->not_written();
                return FileSaveResult{FileSaveEnd::Failed, bytes.error().message, false};
            }
            FileSave save;
            save.path = request.written;
            save.in_place = in_place;
            save.mode = request.mode;
            if (request.baseline) {
                save.unchanged = [&request](const struct stat& now) {
                    const DiskState disk{
                        true, file_time_us(now.st_mtim.tv_sec, now.st_mtim.tv_nsec / 1000),
                        static_cast<std::uint64_t>(now.st_size)};
                    return !changed_since_baseline(*request.baseline, disk);
                };
            }
            return save_file(save, bytes.value());
        },
        [this](const FileSaveResult& result) { on_written(result); }, BackgroundPriority::Promised);
}

void DocumentSaver::on_written(const FileSaveResult& result) {
    switch (result.end) {
    case FileSaveEnd::NeedsInPlace: {
        std::function<void()> go_on = [this, alive = std::weak_ptr<bool>(alive_)] {
            if (!alive.expired()) {
                write(true);
            }
        };
        if (callbacks_.before_in_place) {
            callbacks_.before_in_place(std::move(go_on));
        } else {
            go_on();
        }
        return;
    }
    case FileSaveEnd::Written:
        logging::debug("saved in " + std::to_string((g_get_monotonic_time() - started_) / 1000) +
                       " ms");
        finish(Outcome::Saved, std::string());
        return;
    case FileSaveEnd::ChangedOnDisk:
        finish(Outcome::ChangedOnDisk, std::string());
        return;
    case FileSaveEnd::Failed:
        finish(Outcome::Failed, result.error);
        return;
    }
}

// The callback may destroy this object, so it runs from a local copy.
void DocumentSaver::finish(Outcome outcome, const std::string& error) {
    const std::function<void(Outcome, const std::string&)> finished = callbacks_.finished;
    finished(outcome, error);
}

} // namespace vermilion::ui
