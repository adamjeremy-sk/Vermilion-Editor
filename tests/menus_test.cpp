// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The menus of another program built on the editor: they come from the catalogue named as its
// folder, as the rest of its texts do. The test skips without the German locale that the build
// makes.

#include "ui/menus.h"

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <clocale>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>

#include "core/editor_program.h"
#include "core/translate.h"
#include "test_resource.h"

namespace {

// The label of the menu bar's first menu.
std::string first_label(GtkBuilder* builder) {
    GObject* menubar = gtk_builder_get_object(builder, "menubar"); // borrowed
    if (menubar == nullptr) {
        return "no menu bar";
    }
    g_autofree char* label = nullptr;
    g_menu_model_get_item_attribute(G_MENU_MODEL(menubar), 0, G_MENU_ATTRIBUTE_LABEL, "s", &label);
    return label != nullptr ? label : "no label";
}

TEST(MenusTest, AnotherProgramsMenusComeFromItsOwnCatalogue) {
    setenv("LOCPATH", VERMILION_TEST_LOCALES, 1);
    setenv("LC_ALL", "de_DE.UTF-8", 1);
    unsetenv("LANGUAGE");
    if (std::setlocale(LC_ALL, "") == nullptr) {
        GTEST_SKIP() << "no German locale: the package locales is not installed";
    }
    if (!gtk_init_check()) {
        GTEST_SKIP() << "no display";
    }
    test_resource::register_once();
    // The German catalogue under the other program's name, alone in a folder of its own: nothing is
    // left to find under "vermilion".
    g_autofree char* folder = g_dir_make_tmp("vermilion-menus-XXXXXX", nullptr);
    ASSERT_NE(folder, nullptr);
    const std::filesystem::path messages = std::filesystem::path(folder) / "de" / "LC_MESSAGES";
    std::filesystem::create_directories(messages);
    std::filesystem::copy_file(std::filesystem::path(VERMILION_TEST_TRANSLATIONS) /
                                   "de/LC_MESSAGES/vermilion.mo",
                               messages / "other.mo");
    vermilion::EditorProgram other;
    other.folder = "other";
    vermilion::set_program(std::move(other));
    vermilion::start_translations(folder, "de");
    EXPECT_STREQ(vermilion::translation_domain(), "other");
    EXPECT_STREQ(vermilion::tr("_Save"), "_Speichern");
    EXPECT_EQ(first_label(vermilion::ui::build_menus().get()), "_Datei");
    std::filesystem::remove_all(folder);
}

} // namespace
