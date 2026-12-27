// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for DocumentList: untitled numbering, the active document on close, flags and reordering.

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "core/document_list.h"

namespace {

using vermilion::DocumentId;
using vermilion::DocumentList;

std::vector<std::string> titles(const DocumentList& list) {
    std::vector<std::string> out;
    for (const vermilion::DocumentRecord& record : list.records()) {
        out.push_back(record.title);
    }
    return out;
}

TEST(DocumentList, FirstUntitledIsActiveAndUnmodified) {
    DocumentList list;
    DocumentId id = list.add_untitled();
    ASSERT_EQ(list.records().size(), 1u);
    EXPECT_EQ(list.records()[0].title, std::string("Untitled 1"));
    EXPECT_FALSE(list.records()[0].modified);
    ASSERT_TRUE(list.active().has_value());
    EXPECT_EQ(*list.active(), id);
    EXPECT_FALSE(list.empty());
}

TEST(DocumentList, UntitledTakesLowestFreeNumber) {
    DocumentList list;
    DocumentId one = list.add_untitled();
    DocumentId two = list.add_untitled();
    list.add_untitled();
    ASSERT_TRUE(list.close(one));
    ASSERT_TRUE(list.close(two));
    list.add_untitled();
    list.add_untitled();
    list.add_untitled();
    EXPECT_EQ(titles(list),
              (std::vector<std::string>{"Untitled 3", "Untitled 1", "Untitled 2", "Untitled 4"}));
}

TEST(DocumentList, ClosingActiveSelectsLeftNeighbour) {
    DocumentList list;
    DocumentId a = list.add_untitled();
    DocumentId b = list.add_untitled();
    list.add_untitled();
    ASSERT_TRUE(list.set_active(b));
    ASSERT_TRUE(list.close(b));
    ASSERT_TRUE(list.active().has_value());
    EXPECT_EQ(*list.active(), a);
}

TEST(DocumentList, ClosingFirstPositionSelectsRightNeighbour) {
    DocumentList list;
    DocumentId a = list.add_untitled();
    DocumentId b = list.add_untitled();
    list.add_untitled();
    ASSERT_TRUE(list.set_active(a));
    ASSERT_TRUE(list.close(a));
    ASSERT_TRUE(list.active().has_value());
    EXPECT_EQ(*list.active(), b);
}

TEST(DocumentList, ClosingInactiveKeepsActive) {
    DocumentList list;
    DocumentId a = list.add_untitled();
    list.add_untitled();
    DocumentId c = list.add_untitled();
    ASSERT_TRUE(list.close(a));
    ASSERT_TRUE(list.active().has_value());
    EXPECT_EQ(*list.active(), c);
}

TEST(DocumentList, ClosingLastDocumentLeavesNoneActive) {
    DocumentList list;
    DocumentId a = list.add_untitled();
    ASSERT_TRUE(list.close(a));
    EXPECT_TRUE(list.empty());
    EXPECT_FALSE(list.active().has_value());
}

TEST(DocumentList, UnknownIdIsRejected) {
    DocumentList list;
    DocumentId a = list.add_untitled();
    DocumentId unknown = a + 100;
    EXPECT_FALSE(list.close(unknown));
    EXPECT_FALSE(list.set_active(unknown));
    EXPECT_FALSE(list.set_modified(unknown, true));
    EXPECT_FALSE(list.move(unknown, 0));
    EXPECT_EQ(list.find(unknown), nullptr);
    EXPECT_FALSE(list.index_of(unknown).has_value());
    EXPECT_EQ(list.records().size(), 1u);
    ASSERT_TRUE(list.active().has_value());
    EXPECT_EQ(*list.active(), a);
}

TEST(DocumentList, ModifiedFlagAndCount) {
    DocumentList list;
    list.add_untitled();
    DocumentId b = list.add_untitled();
    ASSERT_TRUE(list.set_modified(b, true));
    ASSERT_NE(list.find(b), nullptr);
    EXPECT_TRUE(list.find(b)->modified);
    EXPECT_EQ(list.modified_count(), 1u);
    ASSERT_TRUE(list.set_modified(b, false));
    EXPECT_EQ(list.modified_count(), 0u);
}

TEST(DocumentList, MoveReordersAndKeepsActive) {
    DocumentList list;
    DocumentId a = list.add_untitled();
    list.add_untitled();
    DocumentId c = list.add_untitled();
    ASSERT_TRUE(list.move(a, 2));
    EXPECT_EQ(titles(list), (std::vector<std::string>{"Untitled 2", "Untitled 3", "Untitled 1"}));
    ASSERT_TRUE(list.move(a, 0));
    EXPECT_EQ(titles(list), (std::vector<std::string>{"Untitled 1", "Untitled 2", "Untitled 3"}));
    ASSERT_TRUE(list.move(a, 99));
    EXPECT_EQ(titles(list), (std::vector<std::string>{"Untitled 2", "Untitled 3", "Untitled 1"}));
    ASSERT_TRUE(list.index_of(a).has_value());
    EXPECT_EQ(*list.index_of(a), 2u);
    ASSERT_TRUE(list.active().has_value());
    EXPECT_EQ(*list.active(), c);
}

TEST(DocumentList, SetActiveSwitches) {
    DocumentList list;
    DocumentId a = list.add_untitled();
    list.add_untitled();
    ASSERT_TRUE(list.set_active(a));
    ASSERT_TRUE(list.active().has_value());
    EXPECT_EQ(*list.active(), a);
}

// Every place is kept by id; it must be right after each way in which the order changes.
TEST(DocumentList, TheKeptPlacesFollowEveryChangeOfTheOrder) {
    DocumentList list;
    std::vector<DocumentId> ids;
    for (int i = 0; i < 9; ++i) {
        ids.push_back(list.add_untitled());
    }
    const auto places_are_right = [&list] {
        for (std::size_t i = 0; i < list.records().size(); ++i) {
            if (list.index_of(list.records()[i].id) != i) {
                return false;
            }
        }
        return true;
    };
    EXPECT_TRUE(places_are_right());
    for (const auto& [from, to] : std::vector<std::pair<int, std::size_t>>{
             {0, 5}, {8, 0}, {3, 3}, {4, 99}, {2, 1}, {7, 6}}) {
        ASSERT_TRUE(list.move(ids[static_cast<std::size_t>(from)], to));
        EXPECT_TRUE(places_are_right()) << from << " to " << to;
    }
    for (const int gone : {4, 0, 8}) {
        ASSERT_TRUE(list.close(ids[static_cast<std::size_t>(gone)]));
        EXPECT_FALSE(list.index_of(ids[static_cast<std::size_t>(gone)]).has_value());
        EXPECT_TRUE(places_are_right()) << gone;
    }
    EXPECT_EQ(list.closed(), 3U);
}

TEST(DocumentList, IdsAreNeverReused) {
    DocumentList list;
    DocumentId a = list.add_untitled();
    ASSERT_TRUE(list.close(a));
    DocumentId b = list.add_untitled();
    EXPECT_NE(a, b);
    EXPECT_EQ(list.records()[0].title, std::string("Untitled 1"));
}

} // namespace
