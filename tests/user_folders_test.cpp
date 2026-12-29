// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the folders that the environment names.

#include <gtest/gtest.h>

#include <glib.h>

#include <map>
#include <optional>
#include <string>

#include "core/user_folders.h"

namespace {

class UserFolders : public ::testing::Test {
protected:
    void SetUp() override {
        for (const char* name : {"XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_DATA_HOME",
                                 "XDG_CACHE_HOME", "XDG_RUNTIME_DIR", "HOME"}) {
            const char* value = g_getenv(name);
            before_[name] = value != nullptr ? std::optional<std::string>(value) : std::nullopt;
        }
    }
    void TearDown() override {
        for (const auto& [name, value] : before_) {
            if (value) {
                g_setenv(name.c_str(), value->c_str(), TRUE);
            } else {
                g_unsetenv(name.c_str());
            }
        }
    }
    std::map<std::string, std::optional<std::string>> before_;
};

TEST_F(UserFolders, ARelativeOneIsIgnored) {
    for (const auto& [name, value] : before_) {
        for (const char* relative : {"~/.local/state", "state", "./state", "../x"}) {
            g_setenv(name.c_str(), relative, TRUE);
            vermilion::ignore_relative_folders();
            EXPECT_EQ(g_getenv(name.c_str()), nullptr) << name << " " << relative;
        }
    }
}

TEST_F(UserFolders, AnAbsoluteOneStays) {
    for (const auto& [name, value] : before_) {
        g_setenv(name.c_str(), "/tmp/some folder", TRUE);
        vermilion::ignore_relative_folders();
        EXPECT_STREQ(g_getenv(name.c_str()), "/tmp/some folder") << name;
    }
}

} // namespace
