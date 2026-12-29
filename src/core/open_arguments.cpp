// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The files named on the command line: what each one is, the questions and refusals, the list.

#include "core/open_arguments.h"

#include <glib.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <set>
#include <string>
#include <string_view>

#include "core/file_place.h"
#include "core/shown_name.h"
#include "core/translate.h"

namespace vermilion {

namespace {

// What stat() found: a regular file, a folder, or anything else.
PathKind kind_of(mode_t mode) {
    if (S_ISREG(mode)) {
        return PathKind::File;
    }
    return S_ISDIR(mode) ? PathKind::Directory : PathKind::Other;
}

} // namespace

PathLook look_at_path(const std::string& path) {
    return look_at_path_in(path, KernelView{});
}

std::optional<std::string> same_file_among(const std::string& path,
                                           const std::vector<std::string>& others) {
    struct stat wanted {};
    if (::stat(path.c_str(), &wanted) != 0) {
        return std::nullopt;
    }
    for (const std::string& other : others) {
        struct stat st {};
        if (::stat(other.c_str(), &st) == 0 && st.st_dev == wanted.st_dev &&
            st.st_ino == wanted.st_ino) {
            return other;
        }
    }
    return std::nullopt;
}

PathLook look_at_path_in(const std::string& path, const KernelView& kernel) {
    struct stat st;
    if (::stat(path.c_str(), &st) != 0) {
        const PathKind kind =
            errno == ENOENT || errno == ENOTDIR ? PathKind::Missing : PathKind::File;
        return PathLook{kind, std::nullopt, encrypted_place(path, kernel)};
    }
    PathLook look{kind_of(st.st_mode), std::nullopt,
                  encrypted_place(major(st.st_dev), minor(st.st_dev), kernel)};
    if (!look.place) {
        look.place = encrypted_place_by_name(path, kernel);
    }
    if (!look.place) {
        std::unique_ptr<gchar, decltype(&g_free)> folder(g_path_get_dirname(path.c_str()), &g_free);
        look.place = encrypted_place(folder.get(), kernel);
    }
    if (look.kind == PathKind::File) {
        look.size = static_cast<std::uint64_t>(st.st_size);
        const Result<std::string> target = file_place(path);
        look.target = target ? target.value() : std::string();
        look.several_names = st.st_nlink > 1;
    }
    return look;
}

Answer parse_answer(std::string_view text) {
    auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && blank(text[begin])) {
        ++begin;
    }
    while (end > begin && blank(text[end - 1])) {
        --end;
    }
    const std::string typed(text.substr(begin, end - begin));
    std::string word = typed;
    if (g_utf8_validate(typed.c_str(), static_cast<gssize>(typed.size()), nullptr) != FALSE) {
        g_autofree char* small = g_utf8_strdown(typed.c_str(), static_cast<gssize>(typed.size()));
        word = small;
    }
    // Translators: what is typed for Yes and for No, in small letters: the letter that the question
    // "Create it? (Y/n)" shows, and the word. The English ones are always understood too.
    const auto is = [&word](const char* answer) {
        // Typed without its accent too: si for sí, nao for não.
        g_autofree char* plain = g_str_to_ascii(answer, "C");
        return word == answer || (word == plain && word.find('?') == std::string::npos);
    };
    if (word.empty() || word == "y" || word == "yes" || is(tr_in("typed answer", "y")) ||
        is(tr_in("typed answer", "yes"))) {
        return Answer::Yes;
    }
    if (word == "n" || word == "no" || is(tr_in("typed answer", "n")) ||
        is(tr_in("typed answer", "no"))) {
        return Answer::No;
    }
    return Answer::Ask;
}

std::string missing_prompt(const std::string& name, const std::string& leads_to) {
    if (!leads_to.empty()) {
        return fill(tr("'{file}' leads to '{target}', which does not exist. Create it? (Y/n)"),
                    {{"file", name}, {"target", leads_to}});
    }
    return fill(tr("'{file}' does not exist. Create it? (Y/n)"), {{"file", name}});
}

std::string directory_message(const std::string& name) {
    return fill(tr("{file} is a directory, not a file"), {{"file", name}});
}

std::string not_regular_message(const std::string& name) {
    return fill(tr("{file} is not a regular file"), {{"file", name}});
}

std::string missing_no_terminal_message(const std::string& name) {
    return fill(tr("{file} does not exist"), {{"file", name}});
}

std::string not_local_message(const std::string& name) {
    return fill(tr("Cannot open {file}: only files on this computer can be opened."),
                {{"file", name}});
}

bool is_address(std::string_view argument) {
    const std::size_t colon = argument.find(':');
    if (colon == 0 || colon == std::string_view::npos ||
        g_ascii_isalpha(argument.front()) == FALSE) {
        return false;
    }
    for (const char c : argument.substr(0, colon)) {
        if (g_ascii_isalnum(c) == FALSE && c != '+' && c != '.' && c != '-') {
            return false;
        }
    }
    const std::string scheme(argument.substr(0, colon));
    const std::string_view rest = argument.substr(colon + 1);
    return rest.substr(0, 2) == "//" ||
           (g_ascii_strcasecmp(scheme.c_str(), "file") == 0 && rest.substr(0, 1) == "/");
}

namespace {

// The path without its "..", each taken as the system takes it: from the folder that a link leads
// to, and not from where the link stands. A path without any asks the disk nothing.
std::string without_steps_back(const std::string& path) {
    if ((path + "/").find("/../") == std::string::npos) {
        return path;
    }
    std::string done;
    for (std::size_t at = 0; at < path.size();) {
        const std::size_t end = std::min(path.find('/', at), path.size());
        const std::string part = path.substr(at, end - at);
        at = end + 1;
        if (part == "..") {
            struct stat found {};
            if (::lstat(done.c_str(), &found) == 0 && S_ISLNK(found.st_mode)) {
                const std::unique_ptr<char, decltype(&std::free)> real(
                    ::realpath(done.c_str(), nullptr), &std::free);
                done = real ? real.get() : done;
            }
            done.erase(std::min(done.rfind('/'), done.size()));
        } else if (!part.empty() && part != ".") {
            done += "/" + part;
        }
    }
    return path.back() == '/' || done.empty() ? done + "/" : done;
}

} // namespace

std::string path_of_argument(const std::string& name, const std::string& from) {
    if (name.empty() || (from.empty() && !g_path_is_absolute(name.c_str()))) {
        return {};
    }
    std::string whole = g_path_is_absolute(name.c_str()) ? name : from + "/" + name;
    whole = without_steps_back(whole);
    g_autofree char* path = g_canonicalize_filename(whole.c_str(), nullptr);
    // "new/" is the name of a folder. Without its end it would be taken for that of a file, and one
    // would be made.
    const bool folder = whole.back() == '/' && std::string_view(path) != "/";
    return folder && g_file_test(path, G_FILE_TEST_IS_DIR) == FALSE ? std::string(path) + "/"
                                                                    : std::string(path);
}

ArgumentFile argument_file(const std::string& name, std::string path) {
    g_autofree char* shown = g_filename_display_name(name.c_str());
    ArgumentFile argument;
    argument.name = name.empty() ? "''" : shortened(shown);
    g_autofree char* host = nullptr;
    g_autofree char* local = g_filename_from_uri(name.c_str(), &host, nullptr);
    const bool elsewhere = host != nullptr && g_ascii_strcasecmp(host, "localhost") != 0 &&
                           g_ascii_strcasecmp(host, g_get_host_name()) != 0;
    if (!path.empty() && !elsewhere) {
        argument.path = std::move(path);
    }
    return argument;
}

OpenRequest make_open_request(const std::vector<ArgumentFile>& arguments,
                              const std::vector<std::optional<PathLook>>& looks) {
    OpenRequest request;
    std::set<std::string> seen;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const ArgumentFile& argument = arguments[i];
        if (!argument.path.has_value()) {
            request.messages.push_back(not_local_message(argument.name));
            continue;
        }
        const std::string& path = *argument.path;
        if (!seen.insert(path).second) {
            continue;
        }
        if (i >= looks.size() || !looks[i].has_value()) {
            request.paths.push_back(path);
            continue;
        }
        const PathLook& look = *looks[i];
        switch (look.kind) {
        case PathKind::File:
            request.paths.push_back(path);
            break;
        case PathKind::Missing:
            if (look.place) {
                request.paths.push_back(path);
            } else {
                request.missing.push_back(MissingFile{argument.name, path});
            }
            break;
        case PathKind::Directory:
            request.messages.push_back(directory_message(argument.name));
            break;
        case PathKind::Other:
            request.messages.push_back(not_regular_message(argument.name));
            break;
        }
    }
    return request;
}

} // namespace vermilion
