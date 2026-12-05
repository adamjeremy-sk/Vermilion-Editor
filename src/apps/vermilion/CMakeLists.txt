# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# The light editor `vermilion` (ARCHITECTURE.md 7.12): its main() over the editor base.
add_executable(vermilion main.cpp)
target_link_libraries(vermilion PRIVATE vermilion_editor vermilion_warnings vermilion_noexc)
