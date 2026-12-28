// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the language files inside the program: each comes out as it went in, and the list made
// at build time says of every language what its own file says.

#include <gio/gio.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <string>

#include "core/language_list.h"
#include "language_test_util.h"
#include "ui/languages.h"

namespace {

using namespace vermilion;

using Bytes = std::unique_ptr<GBytes, decltype(&g_bytes_unref)>;

constexpr char kFolder[] = "/io/github/adamjeremy_sk/Vermilion/languages/";

TEST(PackedLanguagesTest, EachFileComesOutAsItWentIn) {
    ui::register_colour_resources();
    std::size_t files = 0;
    for (const auto& entry : std::filesystem::directory_iterator(VERMILION_LANGUAGE_DIR)) {
        const std::string path = kFolder + entry.path().filename().string();
        const Bytes bytes(
            g_resources_lookup_data(path.c_str(), G_RESOURCE_LOOKUP_FLAGS_NONE, nullptr),
            &g_bytes_unref);
        ASSERT_NE(bytes, nullptr) << path;
        gsize size = 0;
        const char* data = static_cast<const char*>(g_bytes_get_data(bytes.get(), &size));
        EXPECT_TRUE(std::string(data, size) == test::read_whole(entry.path())) << path;
        gsize packed = 0;
        guint32 flags = 0;
        ASSERT_TRUE(g_resources_get_info(path.c_str(), G_RESOURCE_LOOKUP_FLAGS_NONE, &packed,
                                         &flags, nullptr));
        EXPECT_NE(flags & G_RESOURCE_FLAGS_COMPRESSED, 0u) << path;
        ++files;
    }
    EXPECT_EQ(files, 176u);
}

TEST(PackedLanguagesTest, TheListSaysWhatTheFilesSay) {
    std::size_t languages = 0;
    for (const std::string& text : test::language_texts()) {
        LanguageList one;
        ASSERT_TRUE(one.add(text).is_ok());
        const std::size_t id = text.find(" id=\"", text.find("<language ")) + 5;
        const std::unique_ptr<char, decltype(&g_free)> name(
            g_ascii_strdown(text.substr(id, text.find('"', id) - id).c_str(), -1), &g_free);
        const LanguageInfo* own = one.find(name.get());
        const LanguageInfo* listed = ui::languages().find(name.get());
        ASSERT_NE(own, nullptr) << name.get();
        ASSERT_NE(listed, nullptr) << name.get();
        EXPECT_EQ(listed->name, own->name);
        EXPECT_EQ(listed->section, own->section) << own->name;
        EXPECT_EQ(listed->globs, own->globs) << own->name;
        EXPECT_EQ(listed->content_types, own->content_types) << own->name;
        ++languages;
    }
    EXPECT_EQ(languages, 176u);
}

TEST(PackedLanguagesTest, EveryLanguageIsReadOutOfTheProgram) {
    for (const std::string& text : test::language_texts()) {
        if (text.find("hidden=\"true\"") != std::string::npos) {
            continue;
        }
        const std::size_t id = text.find(" id=\"", text.find("<language ")) + 5;
        const std::unique_ptr<char, decltype(&g_free)> name(
            g_ascii_strdown(text.substr(id, text.find('"', id) - id).c_str(), -1), &g_free);
        EXPECT_NE(ui::languages().highlighter(name.get()), nullptr)
            << name.get() << ": " << ui::languages().read_error();
    }
}

TEST(PackedLanguagesTest, AListThatIsBrokenIsRefused) {
    const auto none = [](const std::string&) { return std::optional<std::string>(); };
    EXPECT_FALSE(LanguageList().add_heads("", none).is_ok());
    EXPECT_FALSE(
        LanguageList().add_heads("<languages><file name=\"a\"/></languages>", none).is_ok());
    LanguageList list;
    EXPECT_TRUE(list.add_heads("<languages><file name=\"a.lang\"><language id=\"a\" name=\"A\" "
                               "version=\"2.0\"></language></file></languages>",
                               none)
                    .is_ok());
    EXPECT_NE(list.find("a"), nullptr);
    EXPECT_EQ(list.highlighter("a"), nullptr); // its file cannot be had
}

} // namespace
