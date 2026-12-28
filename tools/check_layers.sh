#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Checks that each layer of the source includes only what lies below it.
set -u -o pipefail

# Usage: check_layers.sh [ROOT]
# ROOT (without it, this repository) has the layers in src: text (the text itself, which knows no
# library but C++'s own), gtkx (help with GLib's objects), core, flow and ui, from the bottom up. None but ui may include a header of GTK, Gdk, Pango or cairo, or
# one of a layer above it. Exit: 0; 1 for an include that must not be; 2 for a layer that is missing.

root=${1:-$(CDPATH='' cd "$(dirname "$0")/.." && pwd)}
fail=0
# $1: the layer; $2: what its includes must not begin with, as an extended regular expression.
check() {
  if [ ! -d "$root/src/$1" ]; then
    printf 'MISSING-LAYER src/%s\n' "$1"
    exit 2
  fi
  local found
  found=$(cd "$root" && grep -rnE --include='*.cpp' --include='*.h' \
    "^[[:space:]]*#[[:space:]]*include[[:space:]]*[<\"]($2)" "src/$1" | LC_ALL=C sort)
  if [ -n "$found" ]; then
    printf 'WRONG-LAYER %s\n' "$found"
    fail=1
  fi
}

toolkit='gtk/|gdk/|gsk/|graphene|pango|cairo'
check text "$toolkit|glib|gio/|gmodule|pcre|sys/|unistd|gtkx/|core/|flow/|ui/|apps/"
check gtkx "$toolkit|core/|flow/|ui/|apps/"
check core "$toolkit|gtkx/|flow/|ui/|apps/"
check flow "$toolkit|ui/|apps/"
check ui 'apps/'
if [ "$fail" -eq 0 ]; then
  printf 'layers: clean\n'
fi
exit "$fail"
