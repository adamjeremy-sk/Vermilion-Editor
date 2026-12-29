// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// SettingsFile: settings.ini read and written through GKeyFile.

#include "core/settings_file.h"

#include <glib/gstdio.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <string>
#include <utility>

#include "core/editor_program.h"
#include "core/file_rewrite.h"
#include "core/path_error.h"
#include "core/regular_file.h"
#include "core/translate.h"

namespace vermilion {

namespace {

using KeyFilePtr = std::unique_ptr<GKeyFile, decltype(&g_key_file_free)>;

// What this program does not know stays in the file as it is: notes, and keys with a language.
constexpr GKeyFileFlags kKeepAll =
    static_cast<GKeyFileFlags>(G_KEY_FILE_KEEP_COMMENTS | G_KEY_FILE_KEEP_TRANSLATIONS);

KeyFilePtr new_key_file() {
    return KeyFilePtr(g_key_file_new(), &g_key_file_free);
}

// Reads the file at `path` into `keys`: a regular file only, through RegularFile, and only when it
// is no larger than kSettingsFileLimit.
SettingsLoad read_into(GKeyFile* keys, const std::string& path) {
    RegularFile file;
    if (!file.open(path).is_ok()) {
        GStatBuf info;
        if (g_stat(path.c_str(), &info) != 0 && errno == ENOENT) {
            return SettingsLoad::Missing;
        }
        return SettingsLoad::Unreadable;
    }
    if (file.size() > kSettingsFileLimit) {
        return SettingsLoad::Damaged;
    }
    std::string text(static_cast<std::size_t>(file.size()), '\0');
    std::size_t done = 0;
    while (done < text.size()) {
        const Result<std::size_t> got = file.read(&text[done], text.size() - done);
        if (!got.is_ok()) {
            return SettingsLoad::Unreadable;
        }
        if (got.value() == 0) {
            break;
        }
        done += got.value();
    }
    text.resize(done);
    GError* raw = nullptr;
    if (g_key_file_load_from_data(keys, text.data(), text.size(), kKeepAll, &raw)) {
        return SettingsLoad::Loaded;
    }
    g_error_free(raw);
    return SettingsLoad::Damaged;
}

} // namespace

std::string settings_unusable_message(const std::string& path) {
    return fill(tr("Could not read {path}; using the default settings."), {{"path", path}});
}

SettingsFile::SettingsFile(std::string path) : path_(std::move(path)), keys_(new_key_file()) {}

std::string SettingsFile::default_path() {
    g_autofree char* built = g_build_filename(g_get_user_config_dir(), program().folder.c_str(),
                                              "settings.ini", static_cast<char*>(nullptr));
    return built;
}

SettingsLoad SettingsFile::load() {
    if (!save_failed_) {
        changes_.clear();
    }
    KeyFilePtr fresh = new_key_file();
    const SettingsLoad result = read_into(fresh.get(), path_);
    state_ = result;
    if (result == SettingsLoad::Loaded) {
        keys_ = std::move(fresh);
    } else {
        keys_ = new_key_file();
    }
    put_changes(keys_.get()); // what could not be saved is in use all the same
    return state_;
}

bool SettingsFile::get_bool(const char* group, const char* key, bool fallback) const {
    GError* raw = nullptr;
    const gboolean value = g_key_file_get_boolean(keys_.get(), group, key, &raw);
    if (raw != nullptr) {
        g_error_free(raw);
        return fallback;
    }
    return value != FALSE;
}

void SettingsFile::set_bool(const char* group, const char* key, bool value) {
    const char* text = value ? "true" : "false";
    g_key_file_set_value(keys_.get(), group, key, text);
    remember(group, key, text);
}

int SettingsFile::get_int(const char* group, const char* key, int fallback) const {
    // By hand: GLib tells of a number that is too large as of one that is none.
    g_autofree char* text = g_key_file_get_value(keys_.get(), group, key, nullptr);
    if (text == nullptr) {
        return fallback;
    }
    char* end = nullptr;
    const gint64 value = g_ascii_strtoll(text, &end, 10); // the nearest end when it is too large
    if (end == text || *g_strchug(end) != '\0') {
        return fallback;
    }
    return static_cast<int>(std::clamp<gint64>(value, G_MININT, G_MAXINT));
}

void SettingsFile::set_int(const char* group, const char* key, int value) {
    const std::string text = std::to_string(value);
    g_key_file_set_value(keys_.get(), group, key, text.c_str());
    remember(group, key, text.c_str());
}

std::string SettingsFile::get_string(const char* group, const char* key,
                                     const std::string& fallback) const {
    GError* raw = nullptr;
    g_autofree char* value = g_key_file_get_string(keys_.get(), group, key, &raw);
    if (raw != nullptr) {
        g_error_free(raw);
        return fallback;
    }
    return std::string(value);
}

void SettingsFile::set_string(const char* group, const char* key, const std::string& value) {
    g_key_file_set_string(keys_.get(), group, key, value.c_str());
    g_autofree char* escaped = g_key_file_get_value(keys_.get(), group, key, nullptr);
    remember(group, key, escaped != nullptr ? escaped : "");
}

void SettingsFile::change_string(const char* group, const char* key, TextChange change) {
    g_key_file_set_string(keys_.get(), group, key,
                          change(get_string(group, key, std::string())).c_str());
    remember(group, key, "");
    for (Change& one : changes_) {
        if (one.group == group && one.key == key) {
            one.change = std::move(change);
        }
    }
}

void SettingsFile::remember(const char* group, const char* key, const char* text) {
    for (Change& change : changes_) {
        if (change.group == group && change.key == key) {
            change.value = text;
            change.change = nullptr;
            return;
        }
    }
    changes_.push_back(Change{std::string(group), std::string(key), text, nullptr});
}

Status SettingsFile::save() {
    for (int i = 1; !changes_.empty(); ++i) {
        const Result<bool> saved = try_save(i >= kMostRewrites);
        save_failed_ = !saved;
        if (!saved) {
            return Status::err(saved.error());
        }
    }
    save_failed_ = false;
    return ok_status();
}

void SettingsFile::put_changes(GKeyFile* keys) const {
    for (const Change& change : changes_) {
        if (change.change) {
            g_autofree char* old =
                g_key_file_get_string(keys, change.group.c_str(), change.key.c_str(), nullptr);
            g_key_file_set_string(keys, change.group.c_str(), change.key.c_str(),
                                  change.change(old != nullptr ? old : "").c_str());
            continue;
        }
        g_key_file_set_value(keys, change.group.c_str(), change.key.c_str(), change.value.c_str());
    }
}

Result<bool> SettingsFile::try_save(bool last) {
    const FileTurn turn(path_);
    FileMark seen = FileMark::of(path_);
    KeyFilePtr merged = new_key_file();
    const SettingsLoad on_disk = read_into(merged.get(), path_);
    if (on_disk == SettingsLoad::Unreadable) {
        if (!last) { // another program may just be putting a new file in its place
            constexpr gulong kMomentUs = 2000;
            g_usleep(kMomentUs);
            return Result<bool>::ok(false);
        }
        return Result<bool>::err(
            Error{fill(tr("Could not read {path} before saving the settings"), {{"path", path_}})});
    }

    // The file itself, which a link leads to: the link stays (dotfiles kept in another folder).
    const Result<std::string> target = link_target(path_);
    if (!target.is_ok()) {
        return Result<bool>::err(target.error());
    }
    g_autofree char* folder = g_path_get_dirname(target.value().c_str());
    if (g_mkdir_with_parents(folder, 0700) != 0) {
        const char* reason = g_strerror(errno);
        return Result<bool>::err(Error{
            fill(tr("Could not create {path}: {reason}"), {{"path", folder}, {"reason", reason}})});
    }

    if (on_disk == SettingsLoad::Damaged) {
        if (g_rename(target.value().c_str(), (target.value() + ".bad").c_str()) != 0) {
            const char* reason = g_strerror(errno);
            return Result<bool>::err(Error{fill(tr("Could not move {path} aside: {reason}"),
                                                {{"path", path_}, {"reason", reason}})});
        }
        merged = new_key_file();
        seen = FileMark::of(path_);
    }

    put_changes(merged.get());

    gsize length = 0;
    g_autofree char* text = g_key_file_to_data(merged.get(), &length, nullptr);
    if (length > kSettingsFileLimit) { // load() would take it for damaged
        return Result<bool>::err(write_error(path_, g_strerror(EFBIG)));
    }
    const Result<bool> written = rewrite_file_as_seen(target.value(), std::string(text, length),
                                                      last ? FileMark::of(path_) : seen);
    if (!written.is_ok()) {
        return Result<bool>::err(write_error(path_, written.error().message));
    }

    if (!written.value()) {
        return written;
    }
    keys_ = std::move(merged);
    changes_.clear();
    state_ = SettingsLoad::Loaded;
    return written;
}

} // namespace vermilion
