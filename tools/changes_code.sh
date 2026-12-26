#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Says whether a pull request changes anything that the build or the tests read, for ci.yml: one that
# changes only documents or the website needs neither (LB-50). Reads the names of the changed files
# on standard input, one on each line, and prints "code=true" or "code=false". No name at all counts
# as code: then something went wrong, and everything runs.
# The list is that of the paths-ignore in ci.yml, but for the changelog, which a test reads.
# Usage: git diff --name-only BASE HEAD | changes_code.sh
set -eu

code=false
any=false
while IFS= read -r name || [ -n "$name" ]; do
  any=true
  case $name in
    docs/CHANGELOG.md) code=true ;;
    docs/about/*|website/*) ;;
    docs/*/*) code=true ;;
    docs/*.md) ;;
    */*) code=true ;;
    *.md) ;;
    *) code=true ;;
  esac
done
[ "$any" = true ] || code=true
printf 'code=%s\n' "$code"
