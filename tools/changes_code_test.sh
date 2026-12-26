#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Tests changes_code.sh with lists of names, and that ci.yml ignores no other documents on a push.
# Usage: changes_code_test.sh SOURCE_DIR (77, a skip for ctest, without the workflows)
set -u
source=$1
fail=0
if [ ! -f "$source/.github/workflows/ci.yml" ]; then
  printf 'SKIP no workflows here\n'
  exit 77
fi

says() { # what it is to say, then the names
  local want=$1 got
  shift
  got=$(if [ "$#" -gt 0 ]; then printf '%s\n' "$@"; fi | bash "$source/tools/changes_code.sh")
  if [ "$got" != "code=$want" ]; then
    printf 'FAIL %s for: %s\n' "$got" "$*"
    fail=1
  fi
}

says false README.md
says false README.md docs/roadmap.md docs/about/files-and-folders.md website/blog/a.md
says false website/tools/site.py
says true src/core/zoom.cpp
says true README.md src/core/zoom.cpp docs/roadmap.md
says true docs/manual/help.md
says true docs/CHANGELOG.md
says true .github/workflows/ci.yml
says true CMakeLists.txt
says true po/de.po
says true src/notes.md
says true 'docs/manual/a "quoted" name.md'
says true

# A file that moves out of the code has to be seen under its old name, too.
if ! grep -q -- 'git diff --no-renames --name-only' "$source/.github/workflows/ci.yml"; then
  printf 'FAIL ci.yml follows renames\n'
  fail=1
fi
ignored=$(sed -n '/paths-ignore:/,/pull_request:/s/^ *- //p' "$source/.github/workflows/ci.yml" | tr '\n' ' ')
if [ "$ignored" != "'*.md' 'docs/*.md' 'docs/about/**' 'website/**' " ]; then
  printf 'FAIL ci.yml ignores another list: %s\n' "$ignored"
  fail=1
fi
[ "$fail" -eq 0 ] && printf 'changes_code: every check passed\n'
exit "$fail"
