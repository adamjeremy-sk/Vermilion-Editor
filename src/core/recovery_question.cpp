// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Builds the texts of the start-up question about a recovery copy and judges its file's time.

#include "core/recovery_question.h"
#include "core/shown_name.h"

#include <glib.h>

#include "core/open_messages.h"
#include "core/translate.h"

namespace vermilion {

std::optional<std::string> recovery_path(const RecoveryHeader& header) {
    if (!header.uri.has_value()) {
        return std::nullopt;
    }
    g_autoptr(GError) error = nullptr;
    g_autofree char* path = g_filename_from_uri(header.uri->c_str(), nullptr, &error);
    if (path == nullptr) {
        return std::nullopt;
    }
    return std::string(path);
}

// The two know each other's order of bits: only the type is missing, which is a regular file's.
FilePlace recovery_place(const RecoveryHeader& header) {
    FilePlace place;
    if (header.leads_to) {
        g_autofree char* target = g_filename_from_uri(header.leads_to->c_str(), nullptr, nullptr);
        place.target = target != nullptr ? target : "";
    }
    if (header.mode) {
        place.mode = static_cast<mode_t>(*header.mode);
    }
    return place;
}

std::string recovery_name(const RecoveryHeader& header) {
    if (auto path = recovery_path(header); path.has_value()) {
        return shown_basename(*path);
    }
    if (header.title.has_value()) {
        return header.title.value();
    }
    if (header.uri.has_value()) {
        return header.uri.value();
    }
    return tr("Untitled");
}

FileState file_state(const RecoveryHeader& header, std::optional<FileVersion> current) {
    if (!header.uri.has_value()) {
        return FileState::Untitled;
    }
    if (!current.has_value()) {
        return FileState::Missing;
    }
    if (!header.file_version.has_value()) {
        return FileState::Unknown;
    }
    switch (match(*header.file_version, *current)) {
    case FileMatch::Same:
        return FileState::Unchanged;
    case FileMatch::Unsure: // its bytes are not known here
        return FileState::Unsure;
    case FileMatch::Other:
        break;
    }
    return FileState::Changed;
}

std::string format_recovery_time(std::int64_t microseconds, bool local_time) {
    if (microseconds < 0) {
        return tr("an unknown time");
    }
    g_autoptr(GDateTime) utc = g_date_time_new_from_unix_utc(microseconds / 1000000);
    if (utc == nullptr) {
        return tr("an unknown time");
    }
    GDateTime* chosen = local_time ? g_date_time_to_local(utc) : g_date_time_ref(utc);
    if (chosen == nullptr) {
        return tr("an unknown time");
    }
    g_autoptr(GDateTime) dt = chosen;
    g_autofree char* text = g_date_time_format(dt, "%Y-%m-%d %H:%M:%S");
    if (text == nullptr) {
        return tr("an unknown time");
    }
    return std::string(text);
}

// The time to tell: a file that was put back with an old time was changed later than it says.
static std::int64_t last_change(const RecoveryHeader& header, const FileVersion& now) {
    const bool put_back = header.file_version && header.file_version->mtime_us == now.mtime_us;
    return put_back ? std::max(now.mtime_us, now.changed_us) : now.mtime_us;
}

RecoveryQuestion recovery_question(const RecoveryItem& item, std::size_t number, std::size_t total,
                                   std::optional<FileVersion> current, bool local_time) {
    // The question, with its number when there are several copies.
    const auto numbered = [number, total](const std::string& question) {
        return total > 1 ? fill(tr("{question} ({number} of {total})"),
                                {{"question", question},
                                 {"number", std::to_string(number)},
                                 {"total", std::to_string(total)}})
                         : question;
    };
    if (item.damaged) {
        RecoveryQuestion question;
        question.message = numbered(tr("A recovery copy is damaged."));
        question.detail = fill(tr("The copy {file} cannot be used: {reason}"),
                               {{"file", item.id + ".vrec"}, {"reason", item.problem}}) +
                          "\n" + tr("Decide Later keeps it; Discard deletes it.");
        return question;
    }
    const RecoveryHeader& header = item.header;
    RecoveryQuestion question;
    question.message = numbered(
        fill(tr("Recover unsaved changes to “{title}”?"), {{"title", recovery_name(header)}}));
    // Translators: {time} is 2026-12-24 13:05:00, or "an unknown time".
    question.detail = fill(tr("The copy was made {time}."),
                           {{"time", format_recovery_time(header.copied_us, local_time)}});
    FileState state = file_state(header, current);
    if (state == FileState::Untitled) {
        question.detail += std::string("\n") + tr("The document was never saved to a file.");
        return question;
    }
    std::string file = header.uri.value();
    if (auto path = recovery_path(header); path.has_value()) {
        file = shown_path(*path);
    }
    question.detail += "\n" + fill(tr("File: {path}"), {{"path", file}}) + "\n";
    switch (state) {
    case FileState::Unchanged:
        question.detail += tr("The file has not changed since the copy's text was based on it.");
        break;
    case FileState::Changed: {
        std::string now = format_recovery_time(last_change(header, *current), local_time);
        question.detail += fill(tr("The file was last changed {time}, after the copy's text was "
                                   "based on it. Saving will ask before it overwrites the file."),
                                {{"time", now}});
        break;
    }
    case FileState::Unsure: {
        std::string now = format_recovery_time(last_change(header, *current), local_time);
        question.detail +=
            fill(tr("Something was done to the file {time}, perhaps only to its permissions or its "
                    "name. Saving will ask first if its content may have changed."),
                 {{"time", now}});
        break;
    }
    case FileState::Missing:
        question.detail +=
            tr("The file no longer exists or cannot be read. Saving will write it again.");
        break;
    case FileState::Unknown: {
        std::string now = format_recovery_time(last_change(header, *current), local_time);
        question.detail +=
            fill(tr("The copy does not record which version of the file its text was based on. The "
                    "file was last changed {time}."),
                 {{"time", now}});
        break;
    }
    case FileState::Untitled:
        break;
    }
    return question;
}

} // namespace vermilion
