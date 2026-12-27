// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the program's palettes: light and dark define the same colour names, and all that are
// used.

#include <gio/gio.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "test_resource.h"

namespace {

constexpr char kPrefix[] = "/io/github/adamjeremy_sk/Vermilion/";

class PaletteTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() { test_resource::register_once(); }
};

// The text of the resource below the program's prefix, "" when it is missing.
std::string resource_text(const std::string& name) {
    const std::string path = std::string(kPrefix) + name;
    std::unique_ptr<GBytes, decltype(&g_bytes_unref)> bytes(
        g_resources_lookup_data(path.c_str(), G_RESOURCE_LOOKUP_FLAGS_NONE, nullptr),
        &g_bytes_unref);
    if (!bytes) {
        return "";
    }
    gsize size = 0;
    const char* data = static_cast<const char*>(g_bytes_get_data(bytes.get(), &size));
    return std::string(data, size);
}

bool is_name_char(char c) {
    return (c >= 'a' && c <= 'z') || c == '_';
}

// The names that `sheet` defines with "@define-color NAME", sorted.
std::vector<std::string> defined_names(const std::string& sheet) {
    static const std::string kKey = "@define-color ";
    std::vector<std::string> names;
    for (std::size_t at = sheet.find(kKey); at != std::string::npos;
         at = sheet.find(kKey, at + kKey.size())) {
        std::size_t begin = at + kKey.size();
        std::size_t end = begin;
        while (end < sheet.size() && is_name_char(sheet[end])) {
            ++end;
        }
        names.push_back(sheet.substr(begin, end - begin));
    }
    std::sort(names.begin(), names.end());
    return names;
}

// The colour names that `sheet` uses as "@vm_...", each once, sorted.
std::vector<std::string> used_names(const std::string& sheet) {
    static const std::string kKey = "@vm_";
    std::vector<std::string> names;
    for (std::size_t at = sheet.find(kKey); at != std::string::npos;
         at = sheet.find(kKey, at + kKey.size())) {
        std::size_t begin = at + 1;
        std::size_t end = begin;
        while (end < sheet.size() && is_name_char(sheet[end])) {
            ++end;
        }
        names.push_back(sheet.substr(begin, end - begin));
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

TEST_F(PaletteTest, TheDarkPaletteDefinesTheSameNamesAsTheLightOne) {
    const std::vector<std::string> light = defined_names(resource_text("classic_light.css"));
    const std::vector<std::string> dark = defined_names(resource_text("classic_dark.css"));
    // The thirteen names of the classic look and the three of the Help page (vm_table_head,
    // vm_link, vm_match_bg).
    EXPECT_EQ(light.size(), 16u);
    EXPECT_EQ(dark, light);
    const std::vector<std::string> standard = defined_names(resource_text("standard_light.css"));
    EXPECT_FALSE(standard.empty());
    EXPECT_EQ(defined_names(resource_text("standard_dark.css")), standard);
}

TEST_F(PaletteTest, EveryColourNameTheStructureUsesIsDefinedByTheDarkPalette) {
    const std::vector<std::string> used = used_names(resource_text("classic_structure.css"));
    const std::vector<std::string> dark = defined_names(resource_text("classic_dark.css"));
    EXPECT_FALSE(used.empty());
    for (const std::string& name : used) {
        EXPECT_TRUE(std::binary_search(dark.begin(), dark.end(), name)) << name;
    }
}

} // namespace
