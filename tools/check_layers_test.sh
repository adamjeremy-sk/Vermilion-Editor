#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Tests tools/check_layers.sh on a small made-up source tree.
set -u -o pipefail

# Usage: check_layers_test.sh SCRIPT
if [ "$#" -ne 1 ] || [ ! -x "$1" ]; then
  printf 'usage: check_layers_test.sh SCRIPT\n'
  exit 2
fi
script=$1
root=$(mktemp -d "${TMPDIR:-/tmp}/vermilion-layers.XXXXXX") || exit 2
trap 'rm -rf "$root"' EXIT
fail=0

# Runs the script on the tree and compares its output and exit code; $1 names the case.
expect() {
  local got
  got=$("$script" "$root" 2>&1; printf 'exit=%s' "$?")
  if [ "$got" = "$2" ]; then
    printf 'ok   %s\n' "$1"
  else
    printf 'FAIL %s\n--- got\n%s\n--- wanted\n%s\n' "$1" "$got" "$2"
    fail=1
  fi
}

# $1: the file, whose one include is $2; it is refused, then taken away again.
refused() {
  printf '%s\n' "$2" >"$root/src/$1"
  expect "$1: $2" "WRONG-LAYER src/$1:1:$2"$'\n''exit=1'
  rm "$root/src/$1"
}

mkdir -p "$root"/src/{text,gtkx,core,flow}
expect 'a layer that is missing' 'MISSING-LAYER src/ui'$'\n''exit=2'
mkdir "$root/src/ui"
printf '#include <string>\n#include "text/b.h"\n' >"$root/src/text/a.h"
printf '#include <glib-object.h>\n' >"$root/src/gtkx/a.h"
printf '#include <gio/gio.h>\n#include "core/b.h"\n#include "text/a.h"\n// not #include <gtk/gtk.h>\n' >"$root/src/core/a.cpp"
printf '#include "core/a.h"\n#include "gtkx/a.h"\n#include "flow/b.h"\n' >"$root/src/flow/a.cpp"
printf '#include <gtk/gtk.h>\n#include "flow/a.h"\n#include "core/a.h"\n' >"$root/src/ui/a.cpp"
expect 'every layer with what it may include' 'layers: clean'$'\n''exit=0'
refused flow/b.cpp '#include <gtk/gtk.h>'
refused flow/b.h '#include "ui/editor_page.h"'
refused flow/c.cpp '  #  include <pango/pango.h>'
refused core/b.cpp '#include "flow/a.h"'
refused core/b.h '#include <gdk/gdk.h>'
refused core/c.h '#include "gtkx/a.h"'
refused gtkx/b.h '#include "core/a.h"'
refused gtkx/b.cpp '#include <cairo.h>'
refused text/b.h '#include <glib.h>'
refused text/b.cpp '#include "core/a.h"'
refused text/c.cpp '#include <unistd.h>'
refused ui/b.cpp '#include "apps/vermilion/main.h"'
exit "$fail"
