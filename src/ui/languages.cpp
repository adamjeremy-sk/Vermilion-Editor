// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Takes the language files out of the program's resources, and asks GIO for a name's content type.

#include "ui/languages.h"

#include <gio/gio.h>

#include <iterator>
#include <memory>
#include <string_view>
#include <utility>

#include "core/language_folder.h"
#include "ui/gtkx/string.h"
#include "vermilion_colours.h"

namespace vermilion::ui {

namespace {

constexpr char kFolder[] = "/io/github/adamjeremy_sk/Vermilion/languages/";

// The resources are part of the program, so the texts stay where they are.
void add_all(LanguageList* list) {
    const std::unique_ptr<char*, decltype(&g_strfreev)> names(
        g_resources_enumerate_children(kFolder, G_RESOURCE_LOOKUP_FLAGS_NONE, nullptr),
        &g_strfreev);
    for (char** name = names.get(); name != nullptr && *name != nullptr; ++name) {
        const std::string path = std::string(kFolder) + *name;
        const std::unique_ptr<GBytes, decltype(&g_bytes_unref)> bytes(
            g_resources_lookup_data(path.c_str(), G_RESOURCE_LOOKUP_FLAGS_NONE, nullptr),
            &g_bytes_unref);
        if (!bytes) {
            continue;
        }
        gsize size = 0;
        const char* data = static_cast<const char*>(g_bytes_get_data(bytes.get(), &size));
        const Status added = list->add(std::string_view(data, size));
        if (!added.is_ok()) {
            g_warning("Vermilion: the language file %s: %s", *name, added.error().message.c_str());
        }
    }
}

} // namespace

void register_colour_resources() {
    static const bool registered = [] {
        vermilion_colours_register_resource();
        return true;
    }();
    (void)registered;
}

LanguageList& languages() {
    static LanguageList list;
    static const bool filled = [] {
        register_colour_resources();
        add_all(&list);
        return true;
    }();
    (void)filled;
    return list;
}

PersonalLanguages use_personal_languages(bool on) {
    static bool used = false;
    PersonalLanguages result;
    if (!on && !std::exchange(used, false)) {
        return result;
    }
    used = on;
    LanguageFolder folder;
    if (on) {
        folder = read_language_folder(language_folder_path());
    }
    const std::size_t files = folder.files.size();
    result.refused = std::move(folder.refused);
    std::vector<LanguageRefusal> wrong = languages().set_personal(std::move(folder.files));
    result.files = files - wrong.size();
    std::move(wrong.begin(), wrong.end(), std::back_inserter(result.refused));
    return result;
}

namespace {

std::function<void(const std::string&)>& stopped_listener() {
    static std::function<void(const std::string&)> listener;
    return listener;
}

} // namespace

void listen_for_stopped_language(std::function<void(const std::string& name)> listener) {
    stopped_listener() = std::move(listener);
}

void tell_stopped_language(const std::string& name) {
    if (stopped_listener()) {
        stopped_listener()(name);
    }
}

const LanguageInfo* language_of_file(const std::string& file) {
    if (file.empty()) {
        return nullptr;
    }
    const std::string name = gtkx::take_string(g_path_get_basename(file.c_str()));
    gboolean uncertain = FALSE; // an uncertain type is taken as well
    const std::string type =
        gtkx::take_string(g_content_type_guess(name.c_str(), nullptr, 0, &uncertain));
    return languages().guess(name, type);
}

} // namespace vermilion::ui
