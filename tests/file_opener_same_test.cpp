// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of FileOpener with files that have several names: a file that is open is found by what it
// is. Real files, links and folders, and a list of documents.

#include <glib.h>
#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include "core/document_list.h"
#include "flow/file_opener.h"

namespace {

namespace fs = std::filesystem;
using vermilion::DocumentList;
using vermilion::DocumentRecord;
using vermilion::FileOpener;
using vermilion::PathLook;
using vermilion::ScanResult;
using Names = std::vector<std::string>;

class FileOpenerSameTest : public ::testing::Test {
protected:
    void SetUp() override {
        g_autofree char* folder = g_dir_make_tmp("vermilion-same-XXXXXX", nullptr);
        ASSERT_NE(folder, nullptr);
        root_ = fs::canonical(folder).string();
        fs::create_directory(root_ + "/real");
        write("real/f.txt");
        fs::create_symlink("real/f.txt", root_ + "/link.txt");
        fs::create_symlink("real", root_ + "/folder");
        FileOpener::Callbacks callbacks{
            [](const std::string&) {},
            [this](const std::string&, const std::string&) { ++errors_; },
            [this](const std::string& path) {
                const DocumentRecord* open = list_.find_by_path(path);
                if (open == nullptr) {
                    return false;
                }
                list_.set_active(open->id);
                return true;
            },
            [this](const std::string& path, const std::string& title, const ScanResult& scan,
                   bool) {
                list_.set_target(list_.add_file(path, title, scan.format, false), scan.target);
            },
            [this] { ++idle_; }};
        callbacks.is_open = [this](const std::string& path) {
            return list_.find_by_path(path) != nullptr;
        };
        callbacks.may_be_same = [this](const PathLook& look) {
            const Names others = list_.may_be_same(look.target, look.several_names);
            asked_ += others.size();
            return others;
        };
        opener_ = std::make_unique<FileOpener>(std::move(callbacks), FileOpener::Asker());
    }
    void TearDown() override {
        opener_.reset();
        std::error_code ec;
        fs::remove_all(root_, ec);
    }

    void write(const std::string& name) const { std::ofstream(root_ + "/" + name) << name << '\n'; }

    // Opens the files one after the other, and gives the names of all tabs.
    Names open(const Names& names) {
        Names paths;
        for (const std::string& name : names) {
            paths.push_back(root_ + "/" + name);
        }
        const int before = idle_;
        opener_->open_paths(paths);
        const gint64 end = g_get_monotonic_time() + 10 * G_USEC_PER_SEC;
        while (idle_ == before && g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
        EXPECT_GT(idle_, before);
        Names tabs;
        for (const DocumentRecord& record : list_.records()) {
            tabs.push_back(record.path.substr(root_.size() + 1));
        }
        return tabs;
    }
    std::string active() const {
        return list_.find(*list_.active())->path.substr(root_.size() + 1);
    }

    std::string root_;
    DocumentList list_;
    std::unique_ptr<FileOpener> opener_;
    std::size_t asked_ = 0; // files that the disk was asked about
    int idle_ = 0;
    int errors_ = 0;
};

TEST_F(FileOpenerSameTest, AnyNameOfAnOpenFileIsItsTab) {
    write("other.txt");
    fs::create_hard_link(root_ + "/real/f.txt", root_ + "/second.txt");
    const Names tabs{"real/f.txt", "other.txt"};
    EXPECT_EQ(open(tabs), tabs);
    for (const char* name : {"link.txt", "folder/f.txt", "second.txt"}) {
        open({"other.txt"});
        EXPECT_EQ(open({name}), tabs) << name;
        EXPECT_EQ(active(), "real/f.txt") << name;
    }
    EXPECT_EQ(errors_, 0);
}

TEST_F(FileOpenerSameTest, AlsoWhenTheLinkCameFirstAndInOneRow) {
    EXPECT_EQ(open({"link.txt", "real/f.txt", "folder/f.txt"}), Names{"link.txt"});
}

// The document has the text of the file that its name led to; that one is not what the name leads
// to now.
TEST_F(FileOpenerSameTest, ALinkThatLeadsElsewhereSinceIsAnotherFile) {
    write("other.txt");
    open({"link.txt"});
    fs::remove(root_ + "/link.txt");
    fs::create_symlink("other.txt", root_ + "/link.txt");
    EXPECT_EQ(open({"real/f.txt"}), (Names{"link.txt", "real/f.txt"}));
}

// A document whose place is not known (Save As, a recovered one) is compared on the disk.
TEST_F(FileOpenerSameTest, ANewNameIsFoundToo) {
    write("other.txt");
    open({"other.txt"});
    ASSERT_TRUE(list_.set_path(list_.records()[0].id, root_ + "/link.txt", "link.txt"));
    EXPECT_EQ(open({"real/f.txt"}), Names{"link.txt"});
}

// Thousands of files are opened at once: the disk is asked only about those that may be the same.
TEST_F(FileOpenerSameTest, OrdinaryFilesAreNotComparedOnTheDisk) {
    Names names;
    for (int i = 0; i < 40; ++i) {
        names.push_back(std::to_string(i) + ".txt");
        write(names.back());
    }
    EXPECT_EQ(open(names), names);
    EXPECT_EQ(asked_, 0u);
}

// The disk is slow, so the check of the first is set aside and the second goes ahead of it: both
// were looked at before either was open.
TEST_F(FileOpenerSameTest, AlsoWhenTheDiskGivesBothLate) {
    opener_->set_check_start([](const std::string&) { g_usleep(150 * 1000); });
    opener_->set_waits(10, 60000, 20);
    EXPECT_EQ(open({"real/f.txt", "link.txt"}).size(), 1u);
    const gint64 end = g_get_monotonic_time() + 1 * G_USEC_PER_SEC;
    while (g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(500);
    }
    EXPECT_EQ(list_.records().size(), 1u);
}

} // namespace
