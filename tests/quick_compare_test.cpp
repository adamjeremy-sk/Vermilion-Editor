// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the quick compares' sides and labels, run through the comparison job (LB-41).

#include "core/quick_compare.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "core/diff_choice.h"
#include "core/diff_job.h"
#include "core/document_list.h"
#include "core/text_format.h"
#include "core/text_lines.h"

namespace {

using vermilion::clipboard_request;
using vermilion::ComparedPart;
using vermilion::DiffReport;
using vermilion::DiffRequest;
using vermilion::DocumentRecord;
using vermilion::last_tab_request;
using vermilion::ReportKind;
using vermilion::SourceKind;

DocumentRecord record_of(const std::string& title, const std::string& path) {
    DocumentRecord record;
    record.id = 7;
    record.title = title;
    record.path = path;
    return record;
}

DiffReport run(const DiffRequest& request) {
    return vermilion::compare_sides(vermilion::read_sides(request, {}), {});
}

TEST(QuickCompare, TheLabels) {
    EXPECT_EQ(vermilion::last_tab_label("util.h"), "Last tab: util.h");
    EXPECT_EQ(vermilion::selection_label("main.cpp"), "Selection: main.cpp");
}

TEST(QuickCompare, RearviewDiffHasTheLastTabOnTheLeft) {
    DocumentRecord last = record_of("Untitled 1", "");
    last.format.line_ending = vermilion::LineEnding::CrLf;
    const DiffRequest request =
        last_tab_request(last, "one\n", record_of("a.cpp", "/tmp/a.cpp"), "two\n", 1000);
    EXPECT_EQ(request.left.kind, SourceKind::Text);
    EXPECT_EQ(request.left.text, "one\n");
    EXPECT_EQ(request.left.format.line_ending, vermilion::LineEnding::CrLf);
    EXPECT_EQ(request.left.name, "the text in the last tab");
    EXPECT_EQ(request.left.place, "in the last tab");
    EXPECT_EQ(request.left.syntax_file, "");
    EXPECT_EQ(request.right.text, "two\n");
    EXPECT_EQ(request.right.name, "the text in the editor");
    EXPECT_EQ(request.right.syntax_file, "/tmp/a.cpp");
    EXPECT_EQ(request.long_line_limit, 1000u);
    EXPECT_EQ(run(request).kind, ReportKind::Different);
}

// Text copied from another program can have CR LF line endings: that is no difference.
TEST(QuickCompare, TheClipboardsLineEndingsAreNoDifference) {
    const DiffRequest request =
        clipboard_request("one\r\ntwo\r\n", record_of("a.cpp", "/tmp/a.cpp"), "one\ntwo\n",
                          ComparedPart::Whole, 1000);
    EXPECT_EQ(request.left.name, "the text on the clipboard");
    EXPECT_EQ(request.left.syntax_file, "/tmp/a.cpp");
    EXPECT_EQ(request.right.name, "the text in the editor");
    EXPECT_EQ(run(request).kind, ReportKind::Identical);
}

TEST(QuickCompare, ASelectionIsNamedSo) {
    const DiffRequest request = clipboard_request("one", record_of("a.cpp", "/tmp/a.cpp"), "two",
                                                  ComparedPart::PartOfLine, 1000);
    EXPECT_EQ(request.right.name, "the selected text");
    EXPECT_EQ(request.right.place, "in the selection");
    EXPECT_EQ(run(request).kind, ReportKind::Different);
}

// COMPARE-1 of 0.10.0: every short text on the clipboard against every short passage. Use Left, as
// often as there is a change, must end with two sides that are the same, and leave in the document
// what the clipboard holds, with the passage's own end.
TEST(QuickCompare, UseLeftComesToAnEndForEveryPassage) {
    std::vector<std::string> texts = {""};
    for (std::size_t i = 0; i < texts.size() && texts[i].size() < 4; ++i) {
        for (const char c : {'a', 'b', '\n'}) {
            texts.push_back(texts[i] + c);
        }
    }
    const DocumentRecord record = record_of("a.cpp", "/tmp/a.cpp");
    for (const std::string& clipboard : texts) {
        for (const std::string& selected : texts) {
            if (selected.empty() || clipboard.empty()) {
                continue;
            }
            const bool ends = selected.back() == '\n';
            const ComparedPart part = ends ? ComparedPart::FullLines : ComparedPart::PartOfLine;
            std::string passage = selected;
            int presses = 0;
            for (; presses < 6; ++presses) {
                const auto sides = vermilion::read_sides(
                    clipboard_request(clipboard, record, passage, part, 1000), {});
                const DiffReport report = vermilion::compare_sides(sides, {});
                if (report.layout.changes.empty()) {
                    EXPECT_EQ(report.kind, ReportKind::Identical);
                    break;
                }
                const vermilion::MergeEdit edit = vermilion::choice_edit(
                    sides.left.side.text, sides.right.side.text, report.layout.changes.front(),
                    vermilion::DiffChoice::UseLeft, true);
                passage = sides.right.side.text;
                const std::vector<std::size_t> starts = vermilion::line_starts(passage);
                passage.replace(starts[edit.begin], starts[edit.end] - starts[edit.begin],
                                edit.text);
            }
            std::string wanted = clipboard;
            if (ends && wanted.back() != '\n') {
                wanted += '\n';
            } else if (!ends && wanted.back() == '\n') {
                wanted.pop_back();
            }
            ASSERT_LT(presses, 6) << '"' << clipboard << "\" for \"" << selected << '"';
            EXPECT_EQ(passage, wanted) << '"' << clipboard << "\" for \"" << selected << '"';
        }
    }
}

} // namespace
