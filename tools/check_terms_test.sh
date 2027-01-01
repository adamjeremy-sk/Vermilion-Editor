#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Tests tools/check_terms.sh on descriptions made from the pull request template.
set -u -o pipefail

# Usage: check_terms_test.sh SCRIPT TEMPLATE
if [ "$#" -ne 2 ]; then
  printf 'usage: check_terms_test.sh SCRIPT TEMPLATE\n'
  exit 2
fi
script=$1
empty=$(cat "$2") || exit 2
ticked=$(printf '%s\n' "$empty" | sed 's/^- \[ \] I agree to the/- [x] I agree to the/')
fail=0

# expect NAME CODE AUTHOR DESCRIPTION
expect() {
  printf '%s\n' "$4" | "$script" "$3" owner >/dev/null 2>&1
  local code=$?
  if [ "$code" -eq "$2" ]; then
    printf 'ok   %s\n' "$1"
  else
    printf 'FAIL %s: exit %s, wanted %s\n' "$1" "$code" "$2"
    fail=1
  fi
}

expect 'the template as it comes' 1 someone "$empty"
expect 'the template, ticked' 0 someone "$ticked"
expect 'a capital X' 0 someone "${ticked/\[x\]/[X]}"
expect 'lines ending as the web form sends them' 0 someone "$(printf '%s\n' "$ticked" | sed 's/$/\r/')"
expect 'no description' 1 someone ''
# The box's line alone: the template's own comment would close one opened before it.
line=$(printf '%s\n' "$ticked" | grep 'contributor terms')
expect 'the box inside a comment' 1 someone "<!--
$line
-->"
expect 'the box after an open comment' 1 someone "<!--
$line"
expect 'other words behind the box' 1 someone '- [x] I agree to the contributor terms, except the second.'
expect "the owner's own" 0 owner ''
expect 'no author' 2 '' "$ticked"
exit "$fail"
