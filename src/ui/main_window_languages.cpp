// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// MainWindow and the language files of one's own: read at the start and with Apply, when the
// settings say so, and what is wrong with them.

#include <string>
#include <utility>
#include <vector>

#include "core/editor_settings.h"
#include "core/language_folder.h"
#include "core/shown_name.h"
#include "core/translate.h"
#include "ui/editor_page.h"
#include "ui/languages.h"
#include "ui/main_window.h"
#include "ui/text_colours.h"

namespace vermilion::ui {

namespace {

// Empty for none.
std::string refusal_message(const std::vector<LanguageRefusal>& refused) {
    if (refused.empty()) {
        return {};
    }
    const LanguageRefusal& first = refused.front();
    const std::string text = fill(tr("The language file “{file}” is not used. {reason}."),
                                  {{"file", shown_name(first.file)}, {"reason", first.reason}});
    const std::size_t more = refused.size() - 1;
    return more == 0 ? text
                     : text + " " +
                           fill(tr_count("{count} more is not used either.",
                                         "{count} more are not used either.", more),
                                {{"count", std::to_string(more)}});
}

} // namespace

void MainWindow::start_languages() {
    listen_for_stopped_language([this](const std::string& name) {
        status_.show_message(
            fill(tr("The colours of {language} are off: its patterns take too long."),
                 {{"language", name}}),
            true);
    });
    const PersonalLanguages read =
        use_personal_languages(load_settings(settings_).personal_languages);
    show_refused_languages(read.refused);
}

// The message about the ones before goes: they may be right by now.
void MainWindow::show_refused_languages(const std::vector<LanguageRefusal>& refused) {
    status_.end_message(std::exchange(refused_languages_, refusal_message(refused)));
    if (!refused.empty()) {
        status_.show_message(refused_languages_, true);
    }
}

void MainWindow::apply_languages(const EditorSettings& settings) {
    const PersonalLanguages read = use_personal_languages(settings.personal_languages);
    show_refused_languages(read.refused);
    if (read.refused.empty() && settings.personal_languages && read.files == 0) {
        status_.show_message(fill(tr("There are no language files in {folder}."),
                                  {{"folder", shown_path(language_folder_path())}}));
    }
    for (const DocumentRecord& record : list_.records()) {
        EditorPage* page = tabs_.editor(record.id); // borrowed
        if (page != nullptr && !record.path.empty()) {
            TextColours::of(page->buffer()).set_language(language_of_file(record.path));
        }
    }
}

} // namespace vermilion::ui
