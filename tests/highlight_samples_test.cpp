// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Each text of highlight_samples has the styles that are written down beside it.

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

#include "core/highlight_line.h"
#include "language_test_util.h"

namespace {

using namespace vermilion;

struct Sample {
    const char* file;
    const char* language;
};

// For the names of the tests: a struct is shown as its bytes otherwise.
void PrintTo(const Sample& sample, std::ostream* out) {
    *out << sample.file;
}

constexpr Sample kSamples[] = {
    {"sample.c", "c"},
    {"sample.cpp", "cpp"},
    {"sample.py", "python3"},
    {"utf8.py", "python3"},
    {"sample.sh", "sh"},
    {"sample.js", "js"},
    {"sample.ts", "typescript"},
    {"sample.html", "html"},
    {"sample.css", "css"},
    {"sample.xml", "xml"},
    {"sample.json", "json"},
    {"sample.yaml", "yaml"},
    {"sample.toml", "toml"},
    {"sample.ini", "ini"},
    {"sample.md", "markdown"},
    {"sample.tex", "latex"},
    {"sample.java", "java"},
    {"sample.rs", "rust"},
    {"sample.go", "go"},
    {"sample.php", "php"},
    {"sample.rb", "ruby"},
    {"sample.pl", "perl"},
    {"sample.sql", "sql"},
    {"sample.lua", "lua"},
    {"sample.diff", "diff"},
    {"Makefile", "makefile"},
    {"CMakeLists.txt", "cmake"},
    {"sample.cs", "c-sharp"},
    {"sample.hs", "haskell"},
    {"sample.R", "r"},
    {"sample.desktop", "desktop"},
    {"sample.erb", "erb"},
};

std::string classes_text(int classes) {
    std::string text;
    for (const auto& [bit, name] : {std::pair<int, const char*>{kClassComment, "comment"},
                                    {kClassString, "string"},
                                    {kClassPath, "path"},
                                    {kClassNoSpellCheck, "no-spell-check"}}) {
        if ((classes & bit) != 0) {
            text += (text.empty() ? "" : "+") + std::string(name);
        }
    }
    return text;
}

// A line for each line of the text: its number, the parts with a style as "from-to=styles", from
// the outside in, and after a bar the parts with a class.
std::string described(LineHighlighter& highlighter, const std::string& text) {
    std::ostringstream out;
    std::istringstream in(text);
    std::string line;
    LineState state = kFirstLine;
    LineLooks looks;
    for (int number = 1; std::getline(in, line); ++number) {
        state = highlighter.read(line, state, number == 1, &looks);
        out << number << ":";
        for (const auto& part : looks.looks) {
            out << " " << part.start << "-" << part.end << "=";
            const std::vector<std::string> styles = highlighter.styles(part.look);
            for (std::size_t i = 0; i < styles.size(); ++i) {
                out << (i == 0 ? "" : ">") << styles[i];
            }
        }
        out << (looks.classes.empty() ? "" : " |");
        for (const auto& part : looks.classes) {
            out << " " << part.start << "-" << part.end << "=" << classes_text(part.classes);
        }
        out << "\n";
    }
    return out.str();
}

class HighlightSamplesTest : public testing::TestWithParam<Sample> {};

// VERMILION_WRITE_LOOKS=1 writes the files anew: read the difference before you keep it.
TEST_P(HighlightSamplesTest, HasItsStyles) {
    const std::string folder = VERMILION_SAMPLE_DIR;
    const std::string text = test::read_whole(folder + "/" + GetParam().file);
    ASSERT_FALSE(text.empty());
    const auto highlighter = test::all_languages().highlighter(GetParam().language);
    ASSERT_NE(highlighter, nullptr) << test::all_languages().read_error();
    const std::string found = described(*highlighter, text);
    const std::string kept = folder + "/looks/" + GetParam().file + ".looks";
    if (std::getenv("VERMILION_WRITE_LOOKS") != nullptr) {
        std::ofstream(kept, std::ios::binary) << found;
    }
    std::istringstream one(found);
    std::istringstream other(test::read_whole(kept));
    std::string is;
    std::string wanted;
    while (std::getline(one, is)) {
        ASSERT_TRUE(std::getline(other, wanted)) << is;
        EXPECT_EQ(is, wanted) << GetParam().file;
    }
    EXPECT_FALSE(std::getline(other, wanted)) << wanted;
}

std::string name_of(const testing::TestParamInfo<Sample>& info) {
    std::string name = info.param.file;
    for (char& c : name) {
        c = (std::isalnum(static_cast<unsigned char>(c)) != 0) ? c : '_';
    }
    return name;
}

INSTANTIATE_TEST_SUITE_P(All, HighlightSamplesTest, testing::ValuesIn(kSamples), name_of);

} // namespace
