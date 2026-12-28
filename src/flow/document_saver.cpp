// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The two attempts of a save: a new file in the old one's place, else the old one written in place.

#include "flow/document_saver.h"

#include <glib.h>

#include <utility>

#include "core/file_hash.h"
#include "core/file_stamp.h"
#include "core/log.h"
#include "core/save_watch.h"
#include "core/text_codec.h"

namespace vermilion {

namespace {

// The last answer before the writing. Where the times cannot tell, the file's bytes do; those of a
// file that may not be read are taken for what they were, since its size and its time say so.
bool as_it_was(const Baseline& baseline, const DiskState& disk, const std::string& path) {
    const FileMatch found = match(baseline, disk);
    if (found != FileMatch::Unsure || !baseline.stamp.hash) {
        return found == FileMatch::Same;
    }
    const Result<FileHash> now = hash_file_blocking(path);
    return !now || now.value().hash == baseline.stamp.hash;
}

} // namespace

DocumentSaver::DocumentSaver(Request request, Callbacks callbacks)
    : request_(std::move(request)), callbacks_(std::move(callbacks)),
      started_(g_get_monotonic_time()) {
    write(false);
}

// On a thread of its own: a network share may never answer. A write that has begun goes on to its
// end also when this object is gone: the person has asked for it, and a tab or a window that closes
// takes nothing of that back.
void DocumentSaver::write(bool in_place) {
    work_.run<Written>(
        [request = request_, in_place](const CancelCheck& /*cancelled*/) mutable {
            // Let go here, on this thread: the closure itself lives until the main loop has taken
            // the result, and at the end of the program that loop runs no more.
            const std::shared_ptr<SaveUnderWay> under_way = std::move(request.under_way);
            const Result<std::string> bytes = bytes_for_file(*request.text, request.format);
            if (!bytes) {
                return Written{{FileSaveEnd::Failed, bytes.error().message, false}, {}};
            }
            FileSave save;
            save.path = request.written;
            save.exact_place = true;
            save.in_place = in_place;
            save.mode = request.mode;
            if (request.baseline) {
                save.unchanged = [&request](const struct stat& now) {
                    const DiskState disk{
                        true, file_time_us(now.st_mtim.tv_sec, now.st_mtim.tv_nsec / 1000),
                        static_cast<std::uint64_t>(now.st_size), 0,
                        file_time_us(now.st_ctim.tv_sec, now.st_ctim.tv_nsec / 1000)};
                    return as_it_was(*request.baseline, disk, request.written);
                };
            }
            FileSaveResult result = save_file(save, bytes.value());
            constexpr int kMostTries = 5;
            for (int i = 1; result.end == FileSaveEnd::Touched; ++i) {
                if (i == kMostTries) {
                    result.end = FileSaveEnd::ChangedOnDisk;
                } else {
                    result = save_file(save, bytes.value());
                }
            }
            if (result.end == FileSaveEnd::Written && under_way) {
                under_way->written();
            }
            FileStamp stamp;
            stamp.size = bytes.value().size();
            stamp.hash = hash_bytes(bytes.value().data(), bytes.value().size());
            stamp.mtime_us = 1; // not known: the bytes decide
            return Written{std::move(result), stamp};
        },
        [this](const Written& written) { on_written(written); }, BackgroundPriority::Promised);
}

void DocumentSaver::on_written(const Written& written) {
    const FileSaveResult& result = written.result;
    stamp_ = written.stamp;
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
    case FileSaveEnd::Touched: // write() has settled it
    case FileSaveEnd::ChangedOnDisk:
        finish(Outcome::ChangedOnDisk, std::string());
        return;
    case FileSaveEnd::Failed:
        finish(result.harmed ? Outcome::Harmed : Outcome::Failed, result.error);
        return;
    }
}

// The callback may destroy this object, so it runs from a local copy.
void DocumentSaver::finish(Outcome outcome, const std::string& error) {
    const std::function<void(Outcome, const std::string&)> finished = callbacks_.finished;
    finished(outcome, error);
}

} // namespace vermilion
