#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Installs Vermilion from its unpacked .tar.gz into ~/.local, or removes that install again.
if [ -z "${BASH_VERSION:-}" ]; then exec bash "$0" "$@"; fi # started as `sh install.sh`
set -u
unset CDPATH # with it, cd can go elsewhere, and prints where

# The path without its . and .. components; links stay, and nothing needs to exist.
plain() {
  realpath -ms -- "$1" 2>/dev/null || printf '%s\n' "$1"
}

# An XDG folder: the value $1 when it is an absolute path (the specification has a relative one
# ignored), or else $2.
folder_of() {
  case $1 in
    /*) plain "$1" ;;
    *) plain "$2" ;;
  esac
}

case $HOME in
  *$'\n'*|'')
    printf 'install.sh needs a HOME without a line break.\n' >&2
    exit 1
    ;;
esac
# The list of what was installed has one path on each line.
case ${XDG_DATA_HOME:-} in
  *$'\n'*)
    printf 'install.sh needs an XDG_DATA_HOME without a line break.\n' >&2
    exit 1
    ;;
esac
bin_dir=$(plain "$HOME/.local/bin")
data_dir=$(folder_of "${XDG_DATA_HOME:-}" "$HOME/.local/share")
keep_dir="$data_dir/vermilion"
list="$keep_dir/installed-files"
# The list of an earlier install without XDG_DATA_HOME: the program itself goes to the same place.
usual_list="$HOME/.local/share/vermilion/installed-files"
settings_dir=$(folder_of "${XDG_CONFIG_HOME:-}" "$HOME/.config")/vermilion
here=$(cd "$(dirname "$0")" && pwd -P) || exit 1

# The copy of this script that an install leaves behind removes that install, wherever it is: the
# XDG_DATA_HOME of then may not be set now.
stand_beside_the_list() {
  local beside
  beside=$(plain "$(dirname "$0")")
  if [ -f "$beside/installed-files" ] && [ "${beside##*/}" = vermilion ]; then
    data_dir=${beside%/vermilion}
    keep_dir=$beside
    list="$keep_dir/installed-files"
  fi
}

# Prints the usage text; its first line is fixed.
usage() {
  printf '%s\n' \
    'usage: install.sh [--make-default | --uninstall | --help]' \
    '' \
    'Installs from this unpacked .tar.gz folder into ~/.local without a password: it checks the' \
    'program runs, copies the files, refreshes the menu and icons, and asks about the default.' \
    '--make-default skips the question; --uninstall removes the install, the settings stay.'
}

# True when the path lies under bin_dir/ or data_dir/ and has no . or .. component.
ours() {
  local path=$1
  case $path in
    "$bin_dir"/*|"$data_dir"/*) ;;
    *) return 1 ;;
  esac
  case /$path/ in
    */../*|*/./*) return 1 ;;
  esac
  return 0
}

# The Ubuntu 24.04 package that provides the library; nothing when it is unknown.
package_for() {
  case $1 in
    libgtk-4.so.1) printf 'libgtk-4-1' ;;
    libgraphene-1.0.so.0) printf 'libgraphene-1.0-0' ;;
    libenchant-2.so.2) printf 'libenchant-2-2' ;;
    libpcre2-8.so.0) printf 'libpcre2-8-0' ;;
    libpango-1.0.so.0) printf 'libpango-1.0-0' ;;
    libglib-2.0.so.0|libgobject-2.0.so.0|libgio-2.0.so.0) printf 'libglib2.0-0t64' ;;
    'libstdc++.so.6') printf 'libstdc++6' ;;
  esac
}

# The missing libraries: the `=> not found` lines of ldd and the loader's own line, each once.
missing_libraries() {
  local output=$1
  {
    ldd "$here/bin/vermilion" 2>/dev/null | awk '$3 == "not" { print $1 }'
    printf '%s\n' "$output" | sed -n 's/.*error while loading shared libraries: \([^:]*\):.*/\1/p'
  } | LC_ALL=C sort -u
}

# The highest glibc version the output says is missing; nothing when there is none.
missing_glibc() {
  printf '%s\n' "$1" | sed -n 's/.*version `\(GLIBC_[0-9.]*\)'"'"' not found.*/\1/p' \
    | sed 's/^GLIBC_//' | sort -V | tail -n 1
}

# Keeps the version when the program runs; otherwise prints what is missing and returns 1.
check() {
  local output status
  # What the loader or a library has to say comes on standard error and is no failure.
  output=$("$here/bin/vermilion" --version 2>/dev/null)
  status=$?
  if [ "$status" -eq 0 ]; then
    case $output in
      "Vermilion Editor "*)
        version=${output#Vermilion Editor }
        return 0
        ;;
    esac
  fi
  output=$("$here/bin/vermilion" --version 2>&1)
  printf 'Vermilion cannot run on this system:\n' >&2
  local libraries packages library package known
  libraries=$(missing_libraries "$output")
  packages=''
  known=no
  while IFS= read -r library; do
    [ -n "$library" ] || continue
    package=$(package_for "$library")
    if [ -n "$package" ]; then
      printf '  missing: %s (package %s)\n' "$library" "$package" >&2
      packages="$packages $package"
      known=yes
    else
      printf '  missing: %s\n' "$library" >&2
    fi
  done <<<"$libraries"
  glibc=$(missing_glibc "$output")
  if [ -n "$glibc" ]; then
    printf '  glibc %s or newer is needed (Ubuntu 24.04 or later has it)\n' "$glibc" >&2
  fi
  if [ "$known" = yes ]; then
    printf '  sudo apt install %s\n' \
      "$(printf '%s\n' $packages | LC_ALL=C sort -u | tr '\n' ' ' | sed 's/ $//')" >&2
  elif [ -z "$glibc" ]; then
    printf '%s\n' "$output" >&2
  fi
  printf 'Nothing was installed.\n' >&2
  return 1
}

# Copies the source to a new file beside the destination, with its mode, then renames it over the
# destination: a rename never fails with "Text file busy". The global `copied` gets each destination,
# one absolute path per line, just before the new file is there.
copied=''
new='' # the file that is being written
copy_file() {
  local source=$1 destination=$2 mode=644
  if [ -x "$source" ]; then
    mode=755
  fi
  mkdir -p "$(dirname "$destination")" || return 1
  new=$(mktemp "$destination.XXXXXX") || return 1
  if cp "$source" "$new" && chmod "$mode" "$new"; then
    copied="$copied$destination
"
    mv -fT "$new" "$destination" && return 0
  fi
  rm -f "$new"
  return 1
}

# After a copy that failed: a first install takes its files away again. One over an earlier install,
# its list here or in the usual place, keeps what it has copied: the program was there before.
# Over an older one the files stay, and the list names the new ones too, for --uninstall.
undo_copy() {
  trap '' INT TERM HUP # a second run would take away what the first has put back
  local path
  [ -z "$new" ] || rm -f "$new"
  if [ "$first" = no ]; then
    { cat "$list" 2>/dev/null; printf '%s' "$copied"; } | LC_ALL=C sort -u >"$list.new" \
      && mv -f "$list.new" "$list"
    printf 'The new version was not copied completely. Run install.sh again.\n' >&2
    return
  fi
  while IFS= read -r path; do
    [ -n "$path" ] && rm -f "$path"
  done <<<"$copied"
  rm -f "$list.new"
  rmdir "$keep_dir" 2>/dev/null
  printf 'Nothing was installed.\n' >&2
}

# The files to install, each ended by a NUL: the source, then its destination.
files() {
  local source
  for source in "$here"/bin/*; do
    [ -e "$source" ] || continue
    printf '%s\0%s\0' "$source" "$bin_dir/${source##*/}"
  done
  while IFS= read -r -d '' source; do
    printf '%s\0%s\0' "$source" "$data_dir/${source#"$here/share/"}"
  done < <(find -H "$here/share" -type f -print0 | LC_ALL=C sort -z)
  printf '%s\0%s\0' "$here/install.sh" "$keep_dir/install.sh"
}

# Names what stands where a file belongs and was not installed by this script, and returns 1 then:
# it is the person's own, and only they can say what is to become of it.
nothing_in_the_way() {
  local source destination found=''
  while IFS= read -r -d '' source && IFS= read -r -d '' destination; do
    if [ ! -e "$destination" ] && [ ! -L "$destination" ]; then
      continue
    fi
    if [ ! -d "$destination" ] &&
      { grep -Fxqs -- "$destination" "$list" || grep -Fxqs -- "$destination" "$usual_list"; }; then
      continue
    fi
    # The same file, left by an install that a loss of power ended.
    if [ -f "$destination" ] && [ ! -L "$destination" ] && cmp -s "$source" "$destination"; then
      continue
    fi
    found="$found  $destination
"
  done < <(files)
  [ -n "$found" ] || return 0
  printf 'These are in the way, and were not installed by install.sh:\n%s' "$found" >&2
  printf 'Move them elsewhere or delete them, then run install.sh again.\n' >&2
  printf 'If an earlier install put them there, set XDG_DATA_HOME as it was then instead.\n' >&2
  printf 'Nothing was installed.\n' >&2
  return 1
}

# Copies every file under here/bin and here/share, and the script itself to keep_dir.
copy_files() {
  local source destination
  while IFS= read -r -d '' source && IFS= read -r -d '' destination; do
    copy_file "$source" "$destination" || return 1
  done < <(files)
}

# Removes the old list's paths the new install did not write, but only the ones that are ours,
# and writes the new list through list.new.
write_list() {
  local old path
  old=''
  if [ -f "$list" ]; then
    old=$(cat "$list")
  fi
  if [ -n "$old" ]; then
    while IFS= read -r path; do
      [ -n "$path" ] || continue
      ours "$path" || continue
      if printf '%s\n' "$copied" | grep -Fxq -- "$path"; then
        continue
      fi
      rm -f "$path"
    done <<<"$old"
  fi
  printf '%s' "$copied" >"$list.new" || return 1
  trap '' INT TERM HUP # from here on it is installed
  mv -f "$list.new" "$list"
}

# Refreshes the menu's MIME cache and an existing icon cache; it never creates an icon cache.
refresh() {
  if command -v update-desktop-database >/dev/null 2>&1 && [ -d "$data_dir/applications" ]; then
    update-desktop-database -q "$data_dir/applications"
  fi
  local tool
  tool=$(command -v gtk-update-icon-cache || command -v gtk4-update-icon-cache)
  if [ -n "$tool" ] && [ -f "$data_dir/icons/hicolor/icon-theme.cache" ]; then
    "$tool" -q -t -f "$data_dir/icons/hicolor"
  fi
}

# The two warnings: a .deb install of Vermilion, and bin_dir missing from the PATH.
warn() {
  if [ "$(dpkg-query -W -f='${Status}' vermilion 2>/dev/null)" = 'install ok installed' ]; then
    printf '%s %s\n' \
      "warning: the package vermilion is also installed; remove one: sudo apt remove" \
      "vermilion, or $keep_dir/install.sh --uninstall" >&2
  fi
  case :$PATH: in
    *":$bin_dir:"*) ;;
    *)
      printf '%s %s\n' \
        "warning: $bin_dir is not on your PATH, so the menu hides Vermilion and the command" \
        "vermilion is not found; on Ubuntu, logging in again adds it." >&2
      ;;
  esac
}

# Makes Vermilion the default text editor; its own lines show, and a failure only warns.
make_default() {
  if ! PATH="$bin_dir:$PATH" "$bin_dir/vermilion" --make-default; then
    printf 'warning: vermilion --make-default failed; the install itself is complete.\n' >&2
  fi
  return 0
}

# Asks on a terminal whether Vermilion becomes the default; y is yes, anything else is no.
ask() {
  local answer
  printf 'Make Vermilion your default text editor? [y/N] '
  IFS= read -r answer || return 1
  case $answer in
    y|Y|yes|Yes|YES) return 0 ;;
  esac
  return 1
}

# Installs from here: the check, the files, the list, the refresh, the warnings, the question.
install() {
  if [ ! -x "$here/bin/vermilion" ] || [ ! -d "$here/share" ]; then
    printf '%s %s\n' \
      "install.sh runs only from the unpacked .tar.gz folder, which holds bin/vermilion;" \
      "to remove an install, run $keep_dir/install.sh --uninstall." >&2
    exit 1
  fi
  check || exit 1
  nothing_in_the_way || exit 1
  first=yes
  if [ -f "$list" ] || grep -Fxqs -- "$bin_dir/vermilion" "$usual_list"; then
    first=no
  fi
  mkdir -p "$keep_dir" || exit 1
  trap 'undo_copy; exit 130' INT TERM HUP
  if ! copy_files || ! write_list; then
    undo_copy
    exit 1
  fi
  trap - INT TERM HUP
  refresh
  warn
  if [ "$make_default_flag" = yes ]; then
    make_default
  elif [ -t 0 ]; then
    if ask; then
      make_default
    fi
  fi
  printf 'Vermilion %s is installed in %s/.local.\n' "$version" "$HOME"
  printf 'To remove it: %s/install.sh --uninstall\n' "$keep_dir"
}

# Removes the folders below data_dir that held a file of the list $1 and are empty now, and what
# update-desktop-database made of the menu entries (desktop-file-utils 0.29 also makes an
# intent.cache) when none is left.
remove_empty_folders() {
  local path entry menu="$data_dir/applications"
  # -L: the folder, or one in it, can be a link, as dotfiles managers make them.
  if [ -d "$menu" ] && entry=$(find -L "$menu" -name '*.desktop' -print -quit) &&
    [ -z "$entry" ]; then
    rm -f "$menu/mimeinfo.cache" "$menu/intent.cache"
  fi
  while IFS= read -r path; do
    path=${path%/*}
    while case $path in "$data_dir"/*) ;; *) false ;; esac && rmdir "$path" 2>/dev/null; do
      path=${path%/*}
    done
  done <<<"$1"
}

# Removes the install: the defaults reverted, the list's files, the list and its folder.
uninstall() {
  local path removed=0 outside=0 left='' self=no all
  stand_beside_the_list
  if [ ! -f "$list" ]; then
    printf 'Vermilion is not installed here: %s is missing.\n' "$list" >&2
    exit 1
  fi
  if [ -x "$bin_dir/vermilion" ]; then
    if ! PATH="$bin_dir:$PATH" "$bin_dir/vermilion" --revert-default; then
      printf 'warning: vermilion --revert-default failed; check your default applications.\n' >&2
    fi
  fi
  while IFS= read -r path; do
    [ -n "$path" ] || continue
    if ! ours "$path"; then
      printf 'warning: %s lies outside of %s and %s; it stays.\n' \
        "$path" "$bin_dir" "$data_dir" >&2
      outside=$((outside + 1))
      continue
    fi
    if [ -d "$path" ] && [ ! -L "$path" ]; then # an install writes none, so it is the person's
      printf 'warning: %s is a folder; it stays.\n' "$path" >&2
      outside=$((outside + 1))
      continue
    fi
    # This script goes last: it is needed again when something else stays.
    if [ "$path" = "$keep_dir/install.sh" ]; then
      self=yes
      continue
    fi
    if [ -e "$path" ] || [ -L "$path" ]; then
      if rm -f "$path"; then
        removed=$((removed + 1))
      else
        left="$left$path
"
      fi
    fi
  done < "$list"
  if [ -n "$left" ]; then
    [ "$self" = no ] || left="$left$keep_dir/install.sh
"
    printf '%s' "$left" >"$list.new" && mv -f "$list.new" "$list"
    printf 'Vermilion was not removed completely. Run --uninstall again once these can go:\n' >&2
    printf '%s' "$left" | grep -Fxv -- "$keep_dir/install.sh" >&2
    exit 1
  fi
  if [ "$self" = yes ] && rm -f "$keep_dir/install.sh"; then
    removed=$((removed + 1))
  fi
  if [ "$removed" -eq 0 ] && [ "$outside" -gt 0 ]; then
    printf 'Nothing was removed; %s names the files.\n' "$list" >&2
    exit 1
  fi
  all=$(cat "$list")
  rm -f "$list"
  refresh
  remove_empty_folders "$all
$keep_dir/install.sh"
  printf 'Vermilion was removed. Your settings stay in %s.\n' "$settings_dir"
}

make_default_flag=no
if [ "$#" -eq 0 ]; then
  install
  exit $?
fi
if [ "$#" -ne 1 ]; then
  usage >&2
  exit 2
fi
case $1 in
  --make-default)
    make_default_flag=yes
    install
    exit $?
    ;;
  --uninstall)
    uninstall
    exit $?
    ;;
  --help|-h)
    usage
    exit 0
    ;;
  *)
    usage >&2
    exit 2
    ;;
esac
