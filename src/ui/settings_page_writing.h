// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The Writing tab of the Settings window: typewriter mode, the list of words and spell checking.

#pragma once

#include <gtk/gtk.h>

#include <string>
#include <vector>

#include "core/editor_settings.h"
#include "core/translate.h"
#include "gtkx/signal.h"
#include "ui/settings_page.h"

namespace vermilion::ui {

// What belongs together stands in one row: the check boxes "Typewriter mode" (typewriter_mode) and
// "Centre on a click" (typewriter_click), which is greyed out while the first is off; "Suggest
// words while typing" (suggest_words); the check box "Check spelling" (check_spelling) with a
// drop-down of "System" and each installed dictionary (spelling_language; a language of the
// settings that is not installed is added at the end, so it is kept), or the words "No dictionary
// is installed" when there is none; and the check boxes "Vermilion's word list" and "Personal word
// list" (spelling_vermilion_words, spelling_personal_words). The language is never greyed out: a
// document can be checked by itself. No notes and short labels: the manual says what they do.
class WritingSettingsPage : public SettingsPage {
public:
    // `languages`: the installed dictionaries (SpellChecker::languages()).
    explicit WritingSettingsPage(std::vector<std::string> languages = {});

    GtkWidget* widget() const override { return grid_; }
    void store(EditorSettings& settings) const override;

    // The label of the first entry of the language drop-down: the system's language ("").
    static constexpr const char* kSystemLanguage = tr_later("System");
    // What stands in its place when Enchant finds no dictionary.
    static constexpr const char* kNoDictionary = tr_later("No dictionary is installed");

    // The controls (borrowed), for the tests; language_dropdown() is null without a dictionary and
    // no_dictionary_label() null with one.
    GtkWidget* typewriter_check() const { return typewriter_; }
    GtkWidget* typewriter_click_check() const { return typewriter_click_; }
    GtkWidget* suggest_check() const { return suggest_; }
    GtkWidget* spelling_check() const { return spelling_; }
    GtkWidget* language_dropdown() const { return language_; }
    GtkWidget* no_dictionary_label() const { return no_dictionary_; }
    GtkWidget* vermilion_words_check() const { return vermilion_words_; }
    GtkWidget* personal_words_check() const { return personal_words_; }

protected:
    void show_settings(const EditorSettings& settings) override;

private:
    GtkWidget* build_language();

    std::vector<std::string> languages_; // the drop-down's entries after "System"
    std::string kept_language_;          // a language of the settings that is not installed
    GtkWidget* grid_ = nullptr;          // the widgets are borrowed; the page's widget owns them
    GtkWidget* typewriter_ = nullptr;
    GtkWidget* typewriter_click_ = nullptr;
    GtkWidget* suggest_ = nullptr;
    GtkWidget* spelling_ = nullptr;
    GtkWidget* language_ = nullptr;
    GtkStringList* language_names_ = nullptr; // borrowed; the drop-down owns its model
    GtkWidget* no_dictionary_ = nullptr;
    GtkWidget* vermilion_words_ = nullptr;
    GtkWidget* personal_words_ = nullptr;
    std::vector<gtkx::SignalConnection> signals_;
};

} // namespace vermilion::ui
