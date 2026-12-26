// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for a save whose window has gone: it ends all the same, and the program's end knows it.

#include <gtest/gtest.h>

#include <chrono>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <utility>

#include "core/save_watch.h"
#include "open_test_dir.h"
#include "ui/document_saver.h"

namespace {

using vermilion::ui::DocumentSaver;

class DocumentSaverTest : public open_test::OpenTestDir {};

// At the end of the program the main loop runs no more, so nothing takes the save's result there:
// that must not make the program wait, nor keep the recovery copies.
TEST_F(DocumentSaverTest, ASaveEndsWithoutTheMainLoop) {
    DocumentSaver::Request request;
    request.text = std::make_shared<const std::string>("kept\n");
    request.written = path_of("a.txt");
    request.under_way = std::make_shared<vermilion::SaveUnderWay>();
    bool finished = false;
    auto saver = std::make_unique<DocumentSaver>(
        std::move(request),
        DocumentSaver::Callbacks{
            nullptr, [&finished](DocumentSaver::Outcome, const std::string&) { finished = true; }});
    EXPECT_TRUE(vermilion::saves_under_way()); // from the first moment
    bool copies_deleted = false;
    vermilion::after_saves([&copies_deleted] { copies_deleted = true; });
    saver.reset();
    EXPECT_TRUE(vermilion::end_saves(std::chrono::seconds(10)));
    EXPECT_TRUE(copies_deleted);
    std::ifstream file(path_of("a.txt"));
    const std::string bytes((std::istreambuf_iterator<char>(file)),
                            std::istreambuf_iterator<char>());
    EXPECT_EQ(bytes, "kept\n");
    EXPECT_FALSE(finished);
}

} // namespace
