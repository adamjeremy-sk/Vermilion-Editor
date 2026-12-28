// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Reads a file's state and hash on a GIO worker thread.

#include "flow/file_inspector.h"

#include <gio/gio.h>

#include <cstdint>
#include <memory>
#include <utility>

#include "core/file_hash.h"
#include "core/file_stamp.h"

namespace vermilion {

namespace {

// One inspection on its way: the file looked at, whether its bytes were hashed, the callback and
// the result to hand back on the main loop.
struct InspectJob {
    std::string path;
    bool with_hash = false;
    InspectDone done;
    FileInspection result;
};

void free_job(gpointer data) {
    delete static_cast<InspectJob*>(data);
}

// Whether the times and the hash are of one version of the file. When it is written between the two
// looks they are of none, and a stamp made of both took the new bytes for the ones that a person
// had been told of.
bool look(InspectJob* job) {
    bool one_version = true;
    GError* raw = nullptr;
    GFile* file = g_file_new_for_path(job->path.c_str());
    GFileInfo* info =
        g_file_query_info(file,
                          G_FILE_ATTRIBUTE_STANDARD_TYPE
                          "," G_FILE_ATTRIBUTE_STANDARD_SIZE "," G_FILE_ATTRIBUTE_TIME_MODIFIED
                          "," G_FILE_ATTRIBUTE_TIME_MODIFIED_USEC "," G_FILE_ATTRIBUTE_UNIX_MODE
                          "," G_FILE_ATTRIBUTE_TIME_CHANGED "," G_FILE_ATTRIBUTE_TIME_CHANGED_USEC,
                          G_FILE_QUERY_INFO_NONE, nullptr, &raw);
    // For a link that leads nowhere GIO gives what it knows of the link itself.
    const bool other = info != nullptr && g_file_info_get_file_type(info) != G_FILE_TYPE_REGULAR;
    if (info != nullptr && !other) {
        job->result.readable = true;
        job->result.disk.exists = true;
        job->result.disk.size = g_file_info_get_size(info);
        job->result.disk.mode = g_file_info_get_attribute_uint32(info, G_FILE_ATTRIBUTE_UNIX_MODE);
        // The two numbers, not a GDateTime, which holds the years 1 to 9999 only (LB-30).
        job->result.disk.mtime_us = file_time_us(
            static_cast<std::int64_t>(
                g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_TIME_MODIFIED)),
            g_file_info_get_attribute_uint32(info, G_FILE_ATTRIBUTE_TIME_MODIFIED_USEC));
        job->result.disk.changed_us = file_time_us(
            static_cast<std::int64_t>(
                g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_TIME_CHANGED)),
            g_file_info_get_attribute_uint32(info, G_FILE_ATTRIBUTE_TIME_CHANGED_USEC));
        job->result.looked_us = g_get_real_time();
        if (job->with_hash) {
            Result<FileHash> hashed = hash_file_blocking(job->path);
            job->result.readable = hashed.is_ok();
            if (hashed.is_ok()) {
                const FileHash& read = hashed.value();
                one_version = !read.changed && read.size == job->result.disk.size &&
                              read.mtime_us == job->result.disk.mtime_us;
                if (one_version) {
                    job->result.hash = read.hash;
                }
            }
        }
    } else if (other || g_error_matches(raw, G_IO_ERROR, G_IO_ERROR_NOT_FOUND) ||
               g_error_matches(raw, G_IO_ERROR, G_IO_ERROR_NOT_DIRECTORY)) {
        job->result.readable = true;
        // exists stays false; the time and size stay zero.
    } else {
        job->result.readable = false;
    }
    g_clear_error(&raw);
    g_clear_object(&info);
    g_clear_object(&file);
    return one_version;
}

// Runs on a worker thread: no widget, no GTK call, no global state. A file that never rests is
// told of without a hash, which is taken for a change.
void run(GTask* task, gpointer /*source_object*/, gpointer task_data,
         GCancellable* /*cancellable*/) {
    InspectJob* job = static_cast<InspectJob*>(task_data);
    constexpr int kMostTries = 3;
    for (int i = 0; i < kMostTries; ++i) {
        job->result = FileInspection{};
        if (look(job)) {
            break;
        }
    }
    g_task_return_boolean(task, TRUE);
}

// Runs on the main loop, after run(): the task frees the job after this returns.
void finished(GObject* /*source_object*/, GAsyncResult* result, gpointer /*callback_data*/) {
    InspectJob* job = static_cast<InspectJob*>(g_task_get_task_data(G_TASK(result)));
    InspectDone done = std::move(job->done);
    done(job->result);
}

} // namespace

void inspect_file(const std::string& path, bool with_hash, InspectDone done) {
    InspectJob* job = new InspectJob{path, with_hash, std::move(done), FileInspection{}};
    GTask* task = g_task_new(nullptr, nullptr, finished, nullptr);
    g_task_set_task_data(task, job, free_job);
    g_task_run_in_thread(task, run);
    g_object_unref(task); // the task keeps itself alive until finished() has run
}

} // namespace vermilion
