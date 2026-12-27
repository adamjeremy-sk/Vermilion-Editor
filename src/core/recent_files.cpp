// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The files of File > Open Recent: the list, its place in state.ini and the texts it shows.

#include "core/recent_files.h"
#include "core/shown_name.h"

#include <glib.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "core/translate.h"

namespace vermilion {

namespace {

std::optional<std::string> uri_of_path(const std::string& path) {
    g_autoptr(GError) error = nullptr;
    g_autofree char* uri = g_filename_to_uri(path.c_str(), nullptr, &error);
    if (uri == nullptr) {
        return std::nullopt;
    }
    return std::string(uri);
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n') {
            lines.push_back(text.substr(start, i - start));
            start = i + 1;
        }
    }
    lines.push_back(text.substr(start));
    return lines;
}

std::string doubled_underscores(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        out.push_back(c);
        if (c == '_') {
            out.push_back('_');
        }
    }
    return out;
}

} // namespace

RecentFiles::RecentFiles(const std::vector<std::string>& paths) {
    for (const std::string& path : paths) {
        if (paths_.size() == kRecentLimit) {
            break;
        }
        if (path.empty()) {
            continue;
        }
        if (std::find(paths_.begin(), paths_.end(), path) != paths_.end()) {
            continue;
        }
        paths_.push_back(path);
    }
}

bool RecentFiles::add(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    if (!paths_.empty() && paths_.front() == path) {
        return false;
    }
    remove(path);
    paths_.insert(paths_.begin(), path);
    if (paths_.size() > kRecentLimit) {
        paths_.resize(kRecentLimit);
    }
    return true;
}

bool RecentFiles::remove(const std::string& path) {
    const auto it = std::find(paths_.begin(), paths_.end(), path);
    if (it == paths_.end()) {
        return false;
    }
    paths_.erase(it);
    return true;
}

bool RecentFiles::clear() {
    if (paths_.empty()) {
        return false;
    }
    paths_.clear();
    return true;
}

namespace {

RecentFiles list_of(const std::string& text) {
    std::vector<std::string> paths;
    for (const std::string& line : split_lines(text)) {
        if (std::optional<std::string> path = recent_path(line)) {
            paths.push_back(std::move(*path));
        }
    }
    return RecentFiles(paths);
}

std::string text_of(const RecentFiles& list) {
    std::string text;
    for (const std::string& path : list.paths()) {
        if (const std::optional<std::string> uri = uri_of_path(path)) {
            text += text.empty() ? "" : "\n";
            text += *uri;
        }
    }
    return text;
}

} // namespace

RecentFiles load_recent(const SettingsFile& file, const char* group) {
    return list_of(file.get_string(group, kStateRecent, ""));
}

void store_recent(const RecentFiles& list, SettingsFile& file, const char* group) {
    file.set_string(group, kStateRecent, text_of(list));
}

RecentFiles RecentChanges::apply(RecentFiles list) const {
    for (const auto& [kind, path] : changes_) {
        switch (kind) {
        case Kind::Add:
            list.add(path);
            break;
        case Kind::Remove:
            list.remove(path);
            break;
        case Kind::Clear:
            list.clear();
            break;
        }
    }
    return list;
}

void store_recent(const RecentChanges& changes, SettingsFile& file, const char* group) {
    file.change_string(group, kStateRecent, [changes](const std::string& old) {
        return text_of(changes.apply(list_of(old)));
    });
}

std::vector<RecentEntry> recent_entries(const RecentFiles& list) {
    std::vector<RecentEntry> entries;
    for (const std::string& path : list.paths()) {
        const std::optional<std::string> uri = uri_of_path(path);
        if (!uri.has_value()) {
            continue;
        }
        const std::string name = shown_basename(path);
        entries.push_back(RecentEntry{doubled_underscores(std::string(name)), *uri});
    }
    return entries;
}

std::optional<std::string> recent_path(const std::string& uri) {
    g_autoptr(GError) error = nullptr;
    g_autofree char* host = nullptr;
    g_autofree char* path = g_filename_from_uri(uri.c_str(), &host, &error);
    if (path == nullptr || host != nullptr) {
        return std::nullopt;
    }
    return std::string(path);
}

std::string recent_gone_message(const std::string& path, PathKind kind) {
    switch (kind) {
    case PathKind::Missing:
        return missing_no_terminal_message(shown_path(path));
    case PathKind::Directory:
        return directory_message(shown_path(path));
    case PathKind::Other:
        return not_regular_message(shown_path(path));
    case PathKind::File:
        break;
    }
    return std::string();
}

std::string recent_write_failed_message(const std::string& error) {
    return fill(tr("Could not keep the recent files: {reason}"), {{"reason", error}});
}

} // namespace vermilion
