#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Writes the upstream source tarball of a commit: the same commit always gives the same bytes.
set -u -o pipefail

# Usage: source_tarball.sh COMMIT VERSION OUT
# OUT gets `git archive` of COMMIT under the folder vermilion-VERSION/, compressed with `gzip -n`
# (no name, no time), without these paths:
# - debian/: Debian's packaging comes with each source package instead;
# - reference/: parked code that nothing builds or tests;
# - docs/readability/vermilion-ai-tells/: an MIT-licensed skill for writing the docs, left out so
#   that the tarball holds nothing third-party;
# - opencode.json: the coding agent's settings, which OpenCode would apply, with their permissions,
#   to anyone who opens the unpacked source.
# git archive dates every entry with the commit's time and orders them the same way each time, so
# the PPA's upload and a release's tarball made from the same commit are equal byte for byte. (A
# tree instead of a commit, as the upload's dry run gives, is dated with the current time.)

if [ "$#" -ne 3 ]; then
  printf 'usage: source_tarball.sh COMMIT VERSION OUT\n'
  exit 2
fi
commit=$1
version=$2
out=$3
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel) || exit 2

git -C "$root" archive --format=tar --prefix="vermilion-$version/" "$commit" -- . \
  ':(exclude)debian' ':(exclude)reference' ':(exclude)docs/readability/vermilion-ai-tells' \
  ':(exclude)opencode.json' | gzip -n -9 >"$out" || exit 1
printf '%s  %s\n' "$(sha256sum "$out" | cut -d ' ' -f 1)" "$(basename "$out")"
