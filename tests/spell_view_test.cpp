// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the editor text view's dotted line on a real display (they skip without one): drawn
// under the misspelt words, dotted, in the colour given, a row for each display line of a word.

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <string>
#include <vector>

#include "diff_pixels.h"
#include "spell_test_util.h"

namespace {

using spell_test::SpellDisplayTest;
using vermilion::ui::kMisspeltLight;

class SpellViewTest : public SpellDisplayTest {
protected:
    // The colours at the foot of the character's row, at its left edge and behind the first dot.
    std::vector<std::string> bottom_at(int offset) {
        diff_pixels::wait_drawn(view_);
        const GdkRectangle place = vermilion::ui::own_view_rectangle_of(view_, offset);
        const diff_pixels::Picture picture =
            diff_pixels::picture_of(gtk_widget_get_parent(view_)); // with the view's ground
        const int y = place.y + place.height - 1;
        return {picture.at(place.x, y), picture.at(place.x + 2, y)};
    }
};

TEST_F(SpellViewTest, AMisspeltWordGetsARowOfRedDots) {
    show("Hello wrold\n", nullptr);
    ASSERT_TRUE(settle());
    EXPECT_EQ(bottom_at(6)[0], kMisspeltLight);
    EXPECT_NE(bottom_at(6)[1], kMisspeltLight);
    EXPECT_NE(bottom_at(0)[0], kMisspeltLight); // the word that is spelt right
    text().select({6, 11});
    gtk_widget_grab_focus(view_);
    EXPECT_EQ(bottom_at(6)[0], kMisspeltLight);
}

TEST_F(SpellViewTest, WithCheckingOffNothingIsDotted) {
    show("Hello wrold\n", nullptr);
    ASSERT_TRUE(settle());
    adapter_->set_checking(false);
    EXPECT_NE(bottom_at(6)[0], kMisspeltLight);
    adapter_->set_checking(true);
    ASSERT_TRUE(settle());
    EXPECT_EQ(bottom_at(6)[0], kMisspeltLight);
}

} // namespace
