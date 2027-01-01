#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Checks that a pull request from anyone but the owner has the contributor terms' box ticked.
set -u -o pipefail

# Usage: check_terms.sh AUTHOR OWNER, with the pull request's description on standard input.
# The box is the template's line (.github/pull_request_template.md) with an x in it. A line inside
# an HTML comment does not count, since a reader of the pull request does not see it.
# Exit codes: 0 ticked or the owner's own, 1 not ticked, 2 a bad argument.

if [ "$#" -ne 2 ] || [ -z "$1" ] || [ -z "$2" ]; then
  printf 'usage: check_terms.sh AUTHOR OWNER < DESCRIPTION\n'
  exit 2
fi
if [ "$1" = "$2" ]; then
  printf "terms check: the owner's own pull request\n"
  exit 0
fi

box='- [x] I agree to the [contributor terms](https://github.com/adamjeremy-sk/Vermilion-Editor/blob/main/docs/CONTRIBUTING.md#contributor-terms).'
# The description without carriage returns and comments; a comment left open runs to the end.
seen=$(tr -d '\r' | awk '
  { line = $0; out = ""
    while (line != "") {
      if (inside) { i = index(line, "-->"); if (!i) break; line = substr(line, i + 3); inside = 0 }
      else { i = index(line, "<!--"); if (!i) { out = out line; break }
             out = out substr(line, 1, i - 1); line = substr(line, i + 4); inside = 1 }
    }
    print out }' | sed 's/^- \[X\]/- [x]/; s/[[:space:]]*$//')

if printf '%s\n' "$seen" | grep -qxF -- "$box"; then
  printf 'terms check: agreed\n'
  exit 0
fi
printf 'The contributor terms are not agreed to: tick their box in the description of the pull request.\n'
printf 'The line, as the template has it:\n%s\n' "${box/\[x\]/[ ]}"
exit 1
