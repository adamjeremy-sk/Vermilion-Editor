// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for --make-default's own text edit and its count of the types it wins (LB-8).

#include "core/make_default.h"

#include <gtest/gtest.h>

#include <glib.h>

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "core/default_choices.h"

namespace {

using vermilion::DefaultChoices;
using vermilion::kAddedAssociationsGroup;
using vermilion::kDefaultApplicationsGroup;
using vermilion::kDefaultTypes;
using vermilion::kRemovedAssociationsGroup;
using Strings = std::vector<std::string>;

constexpr char kOwn[] = "io.github.adamjeremy_sk.Vermilion.desktop";

// An `installed` that says yes to the IDs in `present` and counts its questions.
struct Installed {
    std::set<std::string> present;
    int asked = 0;

    bool operator()(const std::string& id) {
        ++asked;
        return present.count(id) != 0;
    }
};

// The list of `type` in `group` of a mimeapps.list text, read by GLib; empty when there is none.
Strings list_of(const std::string& text, const char* group, const std::string& type) {
    std::unique_ptr<GKeyFile, decltype(&g_key_file_free)> key_file(g_key_file_new(),
                                                                   &g_key_file_free);
    Strings ids;
    if (!g_key_file_load_from_data(key_file.get(), text.data(), text.size(), G_KEY_FILE_NONE,
                                   nullptr)) {
        return ids;
    }
    g_auto(GStrv) values =
        g_key_file_get_string_list(key_file.get(), group, type.c_str(), nullptr, nullptr);
    for (gsize i = 0; values != nullptr && values[i] != nullptr; ++i) {
        ids.emplace_back(values[i]);
    }
    return ids;
}

// The user's own choices, programs added to a type and taken away from two, a comment and a group
// of their own.
const std::string kUsersFile =
    "# my note\n"
    "[Default Applications]\n"
    "text/plain=gedit.desktop\n"
    "text/html=firefox.desktop\n"
    "\n"
    "[Added Associations]\n"
    "text/plain=gedit.desktop;\n"
    "\n"
    "[Removed Associations]\n"
    "text/plain=io.github.adamjeremy_sk.Vermilion.desktop;mousepad.desktop;\n"
    "text/x-csrc=io.github.adamjeremy_sk.Vermilion.desktop;\n"
    "\n"
    "[Mine]\n"
    "keep=me\n";

// defaults_after_make_default over `lists`, with `installed` answering.
int after(const std::vector<DefaultChoices>& lists, Installed& installed) {
    return vermilion::defaults_after_make_default(lists, kOwn, std::ref(installed));
}

} // namespace

TEST(ApplyMakeDefault, EveryTypeGetsTheEditorAloneAsItsDefaultAndAsAnAddedProgram) {
    const std::optional<std::string> text = vermilion::apply_make_default("", kOwn);
    ASSERT_TRUE(text.has_value());
    EXPECT_EQ(vermilion::read_default_choices(*text).size(), kDefaultTypes.size());
    for (std::string_view type : kDefaultTypes) {
        const std::string name(type);
        EXPECT_EQ(list_of(*text, kDefaultApplicationsGroup, name), Strings{kOwn}) << name;
        EXPECT_EQ(list_of(*text, kAddedAssociationsGroup, name), Strings{kOwn}) << name;
    }
}

TEST(ApplyMakeDefault, ANewFileIsLaidOutAsGioWroteIt) {
    const std::optional<std::string> text = vermilion::apply_make_default("", kOwn);
    ASSERT_TRUE(text.has_value());
    const std::string first = "[Default Applications]\n"
                              "text/plain=io.github.adamjeremy_sk.Vermilion.desktop\n"
                              "application/x-zerosize=io.github.adamjeremy_sk.Vermilion.desktop\n";
    EXPECT_EQ(text->compare(0, first.size(), first), 0) << *text;
    EXPECT_NE(text->find("\n\n[Added Associations]\n"
                         "text/plain=io.github.adamjeremy_sk.Vermilion.desktop;\n"
                         "application/x-zerosize=io.github.adamjeremy_sk.Vermilion.desktop;\n"),
              std::string::npos)
        << *text;
}

TEST(ApplyMakeDefault, TheUsersOtherChoicesStay) {
    const std::optional<std::string> text = vermilion::apply_make_default(kUsersFile, kOwn);
    ASSERT_TRUE(text.has_value());
    EXPECT_EQ(text->compare(0, 10, "# my note\n"), 0) << *text;
    EXPECT_EQ(list_of(*text, kDefaultApplicationsGroup, "text/plain"), Strings{kOwn});
    EXPECT_EQ(list_of(*text, kDefaultApplicationsGroup, "text/html"), Strings{"firefox.desktop"});
    EXPECT_EQ(list_of(*text, kAddedAssociationsGroup, "text/plain"),
              (Strings{"gedit.desktop", kOwn}));
    EXPECT_EQ(list_of(*text, kRemovedAssociationsGroup, "text/plain"), Strings{"mousepad.desktop"});
    EXPECT_EQ(list_of(*text, kRemovedAssociationsGroup, "text/x-csrc"), Strings{});
    EXPECT_NE(text->find("[Mine]\nkeep=me\n"), std::string::npos) << *text;
}

TEST(ApplyMakeDefault, ASecondRunChangesNothing) {
    const std::optional<std::string> once = vermilion::apply_make_default(kUsersFile, kOwn);
    ASSERT_TRUE(once.has_value());
    EXPECT_EQ(vermilion::apply_make_default(*once, kOwn), once);
}

TEST(ApplyMakeDefault, TextThatIsNotAKeyFileIsRefused) {
    EXPECT_EQ(vermilion::apply_make_default("not [ a key file", kOwn), std::nullopt);
}

TEST(ApplyRevert, TextThatIsNotAKeyFileIsRefusedAlsoWithoutSteps) {
    const std::string broken = std::string(kUsersFile) + "garbage\n";
    const auto steps = vermilion::plan_revert({{"text/plain", "kate.desktop"}},
                                              vermilion::read_default_choices(broken), kOwn,
                                              [](const std::string&) { return true; });
    EXPECT_TRUE(steps.empty());
    EXPECT_FALSE(vermilion::apply_revert(broken, steps, kOwn).has_value());
    EXPECT_EQ(vermilion::apply_revert("", steps, kOwn), "");
}

TEST(ApplyMakeDefault, TheRevertUndoesIt) {
    const vermilion::PreviousDefaults record = vermilion::record_before_make_default(
        {}, vermilion::read_default_choices(kUsersFile), kOwn);
    const std::optional<std::string> made = vermilion::apply_make_default(kUsersFile, kOwn);
    ASSERT_TRUE(made.has_value());
    Installed installed{{"gedit.desktop"}};
    const std::optional<std::string> reverted = vermilion::apply_revert(
        *made,
        vermilion::plan_revert(record, vermilion::read_default_choices(*made), kOwn,
                               std::ref(installed)),
        kOwn);
    ASSERT_TRUE(reverted.has_value());
    EXPECT_EQ(reverted->find(kOwn), std::string::npos) << *reverted;
    const DefaultChoices choices = vermilion::read_default_choices(*reverted);
    EXPECT_EQ(vermilion::first_choice(choices, "text/plain"), "gedit.desktop");
    EXPECT_EQ(vermilion::first_choice(choices, "text/html"), "firefox.desktop");
    EXPECT_EQ(vermilion::first_choice(choices, "text/x-csrc"), "");
    EXPECT_EQ(list_of(*reverted, kAddedAssociationsGroup, "text/plain"), Strings{"gedit.desktop"});
    EXPECT_NE(reverted->find("[Mine]\nkeep=me\n"), std::string::npos) << *reverted;
}

TEST(DefaultsAfterMakeDefault, NoDesktopListsGiveTheEditorEveryType) {
    Installed installed{{"mousepad.desktop"}};
    EXPECT_EQ(after({}, installed), 34);
    EXPECT_EQ(after({DefaultChoices{}, DefaultChoices{}}, installed), 34);
    EXPECT_EQ(installed.asked, 0);
}

TEST(DefaultsAfterMakeDefault, AnInstalledProgramInADesktopListKeepsItsType) {
    Installed installed{{"mousepad.desktop"}};
    EXPECT_EQ(after({{{"text/css", {"mousepad.desktop"}}}}, installed), 33);
}

TEST(DefaultsAfterMakeDefault, AProgramThatIsNotInstalledIsPassedOver) {
    Installed installed{{"mousepad.desktop"}};
    EXPECT_EQ(after({{{"text/css", {"gone.desktop"}}}}, installed), 34);
    EXPECT_EQ(after({{{"text/css", {"gone.desktop", "mousepad.desktop"}}}}, installed), 33);
}

TEST(DefaultsAfterMakeDefault, TheEditorBeforeAnotherProgramWins) {
    Installed installed{{"mousepad.desktop"}};
    EXPECT_EQ(after({{{"text/css", {kOwn, "mousepad.desktop"}}}}, installed), 34);
    EXPECT_EQ(installed.asked, 0);
}

TEST(DefaultsAfterMakeDefault, TheFirstListThatDecidesWins) {
    Installed installed{{"mousepad.desktop", "firefox.desktop"}};
    EXPECT_EQ(after({{{"text/css", {kOwn}}}, {{"text/css", {"mousepad.desktop"}}}}, installed), 34);
    EXPECT_EQ(after({{{"text/html", {"firefox.desktop"}}}, {{"text/css", {"mousepad.desktop"}}}},
                    installed),
              33);
    EXPECT_EQ(
        after({{{"text/css", {"gone.desktop"}}}, {{"text/css", {"mousepad.desktop"}}}}, installed),
        33);
    EXPECT_EQ(after({{{"text/css", {"mousepad.desktop"}}}, {{"text/css", {kOwn}}}}, installed), 33);
}

TEST(DefaultsAfterMakeDefault, TypesOutsideTheListDoNotCount) {
    Installed installed{{"firefox.desktop"}};
    EXPECT_EQ(after({{{"text/html", {"firefox.desktop"}}}}, installed), 34);
    EXPECT_EQ(installed.asked, 0);
}

TEST(DefaultsAfterMakeDefault, EachTypeIsDecidedOnItsOwn) {
    Installed installed{{"mousepad.desktop", "gedit.desktop"}};
    EXPECT_EQ(
        after({{{"text/css", {"mousepad.desktop"}}, {"text/plain", {"gedit.desktop"}}}}, installed),
        32);
    EXPECT_EQ(installed.asked, 2);
}

namespace {

// The text after --make-default and then --revert-default, through the two records.
std::string after_both(const std::string& text) {
    const auto choices =
        vermilion::record_before_make_default({}, vermilion::read_default_choices(text), kOwn);
    const auto associations =
        vermilion::parse_previous_associations(vermilion::format_previous_associations(
            vermilion::associations_before_make_default(text, kOwn)));
    const std::string made = vermilion::apply_make_default(text, kOwn).value_or("not a key file");
    EXPECT_NE(made, text);
    const auto steps = vermilion::plan_revert(choices, vermilion::read_default_choices(made), kOwn,
                                              [](const std::string&) { return true; });
    const std::string back = vermilion::apply_revert(made, steps, kOwn).value_or(made);
    return vermilion::restore_associations(back, associations, choices, kOwn).value_or(back);
}

} // namespace

TEST(RoundTrip, WhatTheUserHadSaidAboutTheEditorComesBack) {
    const std::string own(kOwn);
    const std::string back = after_both(
        "[Default Applications]\ntext/plain=" + own +
        ";gedit.desktop;\n\n[Added Associations]\ntext/x-csrc=" + own +
        ";kate.desktop;\n\n[Removed Associations]\ntext/css=" + own + ";\ntext/html=a.desktop;\n");
    EXPECT_EQ(list_of(back, kDefaultApplicationsGroup, "text/plain"),
              (Strings{own, "gedit.desktop"}));
    EXPECT_EQ(list_of(back, kAddedAssociationsGroup, "text/x-csrc"),
              (Strings{own, "kate.desktop"}));
    EXPECT_EQ(list_of(back, kAddedAssociationsGroup, "text/plain"), Strings{});
    EXPECT_EQ(list_of(back, kRemovedAssociationsGroup, "text/css"), Strings{own});
    EXPECT_EQ(list_of(back, kRemovedAssociationsGroup, "text/html"), Strings{"a.desktop"});
}

TEST(RoundTrip, AListThatChangedSinceOnlyGetsTheEditorAgain) {
    const std::string own(kOwn);
    const std::vector<vermilion::PreviousAssociation> record = {
        {"text/css", true, own + ";a.desktop"}};
    const vermilion::PreviousDefaults defaults = {{"text/css", ""}};
    const auto back = vermilion::restore_associations(
        "[Removed Associations]\ntext/css=b.desktop;\n", record, defaults, kOwn);
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(list_of(*back, kRemovedAssociationsGroup, "text/css"), (Strings{"b.desktop", own}));
}

TEST(PreviousAssociations, LinesThatSayNothingAreDropped) {
    const auto record = vermilion::parse_previous_associations(
        "added text/css a.desktop;b.desktop\nmoved text/css a\nremoved\n\nremoved text/html c");
    ASSERT_EQ(record.size(), 2U);
    EXPECT_FALSE(record[0].removed);
    EXPECT_EQ(record[0].desktop_ids, "a.desktop;b.desktop");
    EXPECT_TRUE(record[1].removed);
    EXPECT_EQ(record[1].type, "text/html");
}

// The person refuses the editor between two runs: that stands after the revert.
TEST(RoundTrip, ARefusalBetweenTwoRunsComesBack) {
    const std::string first = vermilion::apply_make_default("", kOwn).value_or("");
    const auto defaults = vermilion::record_before_make_default({}, {}, kOwn);
    std::string text =
        vermilion::with_list(first, kRemovedAssociationsGroup, "text/css", {kOwn}).value_or("");
    text = vermilion::with_list(text, kAddedAssociationsGroup, "text/css", {}).value_or("");
    const auto record = vermilion::associations_before_make_default(text, kOwn, defaults, {});
    ASSERT_EQ(record.size(), 1U) << "what the first run added is not the person's";
    EXPECT_TRUE(record[0].removed);
    const std::string second = vermilion::apply_make_default(text, kOwn).value_or("");
    EXPECT_EQ(list_of(second, kRemovedAssociationsGroup, "text/css"), Strings{});
    const std::string back =
        vermilion::restore_associations(second, record, defaults, kOwn).value_or("");
    EXPECT_EQ(list_of(back, kRemovedAssociationsGroup, "text/css"), Strings{kOwn});
}

// Another program has been chosen for the type since, so its default is no matter of the revert.
TEST(RoundTrip, ARefusalComesBackAlsoWhereAnotherProgramWasChosen) {
    const std::string own(kOwn);
    const std::string before = "[Removed Associations]\ntext/css=" + own + ";\n";
    const auto record = vermilion::associations_before_make_default(before, kOwn);
    const auto defaults =
        vermilion::record_before_make_default({}, vermilion::read_default_choices(before), kOwn);
    std::string text = vermilion::apply_make_default(before, kOwn).value_or("");
    text = vermilion::with_list(text, kDefaultApplicationsGroup, "text/css", {"kate.desktop"})
               .value_or("");
    const auto steps = vermilion::plan_revert(defaults, vermilion::read_default_choices(text), kOwn,
                                              [](const std::string&) { return true; });
    text = vermilion::apply_revert(text, steps, kOwn).value_or("");
    text = vermilion::restore_associations(text, record, defaults, kOwn).value_or("");
    EXPECT_EQ(list_of(text, kDefaultApplicationsGroup, "text/css"), Strings{"kate.desktop"});
    EXPECT_EQ(list_of(text, kRemovedAssociationsGroup, "text/css"), Strings{own});
    EXPECT_EQ(list_of(text, kAddedAssociationsGroup, "text/css"), Strings{});
}
