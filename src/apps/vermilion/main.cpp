// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The light editor `vermilion` (ARCHITECTURE.md 7.12): its application ID, its recovery folder and
// its --help text; the editor base does the rest (run_program).

#include "ui/program.h"

namespace {

// What --help and -h print.
constexpr char kUsage[] =
    "Usage:\n  vermilion [FILE...]\n  vermilion --diff FILE1 FILE2\n  vermilion --make-default\n  "
    "vermilion --revert-default\n  vermilion --version\n\nOpens the files in tabs. A name that "
    "does not exist is created after a question.\nWith --diff, shows FILE1 against FILE2 in the "
    "Compare window instead.\nWith --make-default, makes Vermilion your default program for text "
    "and source files.\nWith --revert-default, puts your earlier default programs back.\nWith "
    "--version, prints the version.\n";

} // namespace

int main(int argc, char** argv) {
    vermilion::ui::ProgramInfo light;
    light.application_id = "io.github.adamjeremy_sk.Vermilion";
    light.program = vermilion::RecoveryProgram::Light;
    light.usage = kUsage;
    return vermilion::ui::run_program(light, argc, argv);
}
