#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Tests what the package's scripts (debian/config, postinst and postrm) do with the PPA's source and
# its apt pin: added, written again, removed, and left alone where a person wrote them.
set -u -o pipefail

# Usage: check_ppa_files.sh SOURCE_DIR
# Runs copies of the three scripts whose paths under /etc and /usr/share lead into a temporary
# folder, with a debconf of its own that gives the answer written there. Exits 77 (a skip for
# ctest) where SOURCE_DIR has no debian folder, as in the source tarball.

if [ "$#" -ne 1 ]; then
  printf 'usage: check_ppa_files.sh SOURCE_DIR\n'
  exit 2
fi
if [ ! -f "$1/debian/postinst" ]; then
  printf 'SKIP no debian folder\n'
  exit 77
fi
root=$(mktemp -d "${TMPDIR:-/tmp}/vermilion-ppa.XXXXXX") || exit 2
trap 'rm -rf "$root"' EXIT

sources=$root/etc/apt/sources.list.d
ours=$sources/adamjeremy-sk-ubuntu-vermilion-noble.sources
pin=$root/etc/apt/preferences.d/adamjeremy-sk-ubuntu-vermilion.pref
mark='# Added by the vermilion package; purging the package removes this file.'
fail=0

for script in config postinst postrm; do
  sed -e "s|/etc/|$root/etc/|g" -e "s|/usr/share/|$root/usr/share/|g" "$1/debian/$script" \
    >"$root/$script" || exit 2
done

# Passes when $2 (what happened) equals $3 (what should); $1 names the check.
expect() {
  if [ "$2" = "$3" ]; then
    printf 'ok   %s\n' "$1"
  else
    printf 'FAIL %s\n--- got\n%s\n--- wanted\n%s\n' "$1" "$2" "$3"
    fail=1
  fi
}

# An empty system of the release $1.
fresh() {
  rm -rf "$root/etc" "$root/usr"
  mkdir -p "$sources" "$root/etc/apt/preferences.d" "$root/usr/share/debconf" \
    "$root/usr/share/vermilion" || exit 2
  printf 'VERSION_CODENAME=%s\n' "$1" >"$root/etc/os-release"
  printf 'KEY\n\nEND\n' >"$root/usr/share/vermilion/ppa-signing-key.asc"
  printf 'db_get() { RET=$(cat "%s/etc/answer"); }\n' "$root" >"$root/usr/share/debconf/confmodule"
  printf 'db_input() { echo asked; }\ndb_go() { :; }\n' >>"$root/usr/share/debconf/confmodule"
  printf 'db_fget() { RET=$(cat "%s/etc/flag.$2" 2>/dev/null || echo false); }\ndb_fset() { echo "$3" >"%s/etc/flag.$2"; }\n' \
    "$root" "$root" >>"$root/usr/share/debconf/confmodule"
}

# Installs the package with the answer $1 (true or false), upgrades it, answers the question anew
# (dpkg-reconfigure), or purges it. Each prints what the script prints, and its exit code when it is
# not 0.
configure() {
  printf '%s\n' "$1" >"$root/etc/answer"
  sh "$root/postinst" configure "${@:2}" 2>&1 || printf 'exit=%d\n' "$?"
}
install() {
  configure "$1"
}
upgrade() {
  configure "$(cat "$root/etc/answer")" 0.9.0-1
}
reconfigure() {
  DEBCONF_RECONFIGURE=1 configure "$1" 0.9.0-1
}
purge() {
  sh "$root/postrm" purge 2>&1 || printf 'exit=%d\n' "$?"
}

# The text of a file, or "none".
text() {
  if [ -e "$1" ]; then cat "$1"; else printf 'none\n'; fi
}

entry='Types: deb
URIs: https://ppa.launchpadcontent.net/adamjeremy-sk/vermilion/ubuntu/
Suites: noble
Components: main
Signed-By:
 KEY
 .
 END'
pins='Package: *
Pin: release o=LP-PPA-adamjeremy-sk-vermilion
Pin-Priority: 1

Package: vermilion
Pin: release o=LP-PPA-adamjeremy-sk-vermilion
Pin-Priority: 500'
other='# My own.
Types: deb
URIs: https://example.org/ubuntu/
Suites: noble
Components: main'
other_pin='Package: foo
Pin: release o=example
Pin-Priority: 900'

# Passes when the source and the pin hold $2 and $3 ("none" for no file) and nothing else is there.
holds() {
  expect "$1: the source" "$(text "$ours")" "$2"
  expect "$1: the pin" "$(text "$pin")" "$3"
  expect "$1: no file left over" "$(find "$root/etc/apt" -name '*.new')" ''
}

fresh noble
expect 'Yes prints nothing' "$(install true)" ''
holds 'Yes' "$mark
$entry" "$mark
$pins"
expect 'the files can be read by all' "$(stat -c %a "$ours" "$pin" | sort -u)" 644
upgrade
holds 'an upgrade' "$mark
$entry" "$mark
$pins"
reconfigure false
holds 'No' none none
upgrade
holds 'an upgrade after No' none none
reconfigure true
holds 'Yes again' "$mark
$entry" "$mark
$pins"
purge
holds 'a purge' none none

fresh noble
install true
printf '\n%s\n' "$other" >>"$ours"
printf '\n%s\n' "$other_pin" >>"$pin"
upgrade
holds 'an upgrade with entries added' "$mark
$entry

$other" "$mark
$pins

$other_pin"
reconfigure false
holds 'No with entries added' "$mark

$other" "$mark

$other_pin"
reconfigure true
holds 'Yes again with entries added' "$mark
$entry

$other" "$mark
$pins

$other_pin"
purge
holds 'a purge with entries added' "$other" "$other_pin"

fresh noble
install true
for file in "$ours" "$pin"; do
  { printf '# A note of mine.\n\n'; cat "$file"; } | sed 's/$/\r/' >"$file.edited"
  mv "$file.edited" "$file"
done
edited=$(cat "$ours")
edited_pin=$(cat "$pin")
upgrade
holds 'an upgrade after a line above and Windows line endings' "$edited" "$edited_pin"
purge
holds 'a purge after them' '# A note of mine.' '# A note of mine.'

fresh noble
printf 'deb https://ppa.launchpadcontent.net/adamjeremy-sk/vermilion/ubuntu noble main\n' \
  >"$sources/mine.list"
install true
holds "the user's own source of the PPA" none "$mark
$pins"
expect 'and no question is asked' "$(sh "$root/config" configure)" ''
sed -i 's/^Pin-Priority: 500$/Pin-Priority: -1/' "$pin"
upgrade
holds "an upgrade leaves the pin beside the user's own source" none "$mark
$(printf '%s\n' "$pins" | sed 's/500/-1/')"
rm -f "$pin"
upgrade
holds 'and a deleted one deleted' none none
fresh noble
install false
printf 'deb https://ppa.launchpadcontent.net/adamjeremy-sk/vermilion/ubuntu noble main\n' \
  >"$sources/mine.list"
upgrade
holds "the user's own source, added after No" none "$mark
$pins"

fresh noble
printf 'deb https://ppa.launchpadcontent.net/adamjeremy-sk/vermilion-testing/ubuntu noble main\n' \
  >"$sources/testing.list"
expect "a PPA whose name begins with this one's: the question is asked" \
  "$(sh "$root/config" configure)" asked
install true
holds "a PPA whose name begins with this one's" "$mark
$entry" "$mark
$pins"

fresh noble
printf '%s\n' "$other_pin" >"$pin"
expect 'a pin of that name that is not ours is named' "$(install true)" \
  "vermilion: $pin was not written by this package; it is left as it is."
holds 'a pin of that name that is not ours' "$mark
$entry" "$other_pin"
purge
holds 'a purge leaves it' none "$other_pin"

# Turned off by hand, in the way of the Software Sources window and of apt's own manual.
fresh noble
install true
sed -i 's/^Types: deb$/Enabled: no\n&/' "$ours"
upgrade
holds 'an upgrade leaves the PPA off' "$mark
Enabled: no
$entry" "$mark
$pins"
upgrade
expect 'and so does the next one' "$(grep -c '^Enabled: no$' "$ours")" 1
reconfigure true
holds 'Yes to the question turns it on' "$mark
$entry" "$mark
$pins"

# Turned off by hand in other ways: every line, or only its type, in a comment, and the entry taken
# out of a file that holds another one (SYSTEM-1). The file stays as the person left it.
for change in '2,$s/^/#/' 's/^Types/#Types/' 's/^URIs:.*vermilion.*/URIs: http:\/\/example.org\/x/'; do
  fresh noble
  install true
  sed -i "$change" "$ours"
  left=$(cat "$ours")
  upgrade
  upgrade
  expect "an upgrade leaves it off after $change" "$(cat "$ours")" "$left"
done
fresh noble
install true

# Changed by hand in any other way (the SYSTEM-1 of the round of 0.9.3).
sed -i 's/^Components: main$/&\nArchitectures: amd64/' "$ours"
sed -i 's/^Pin-Priority: 500$/Pin-Priority: -1/' "$pin"
upgrade
upgrade
holds 'an upgrade leaves a field and a priority' "$mark
$(printf '%s\n' "$entry" | sed 's/^Components: main$/&\nArchitectures: amd64/')" "$mark
$(printf '%s\n' "$pins" | sed 's/500/-1/')"
rm -f "$pin"
upgrade
upgrade
holds 'an upgrade does not bring a deleted pin back' "$mark
$(printf '%s\n' "$entry" | sed 's/^Components: main$/&\nArchitectures: amd64/')" none
rm -f "$root"/etc/flag.pinned
upgrade
expect 'also not one that a version before 0.9.3 wrote' "$(text "$pin")" none
reconfigure true
holds 'Yes to the question starts afresh' "$mark
$entry" "$mark
$pins"

# Deleted by hand.
rm -f "$ours"
upgrade
holds 'an upgrade does not bring a deleted source back' none none
reconfigure true
holds 'Yes to the question does' "$mark
$entry" "$mark
$pins"

# An upgrade of the system turns every PPA off, and its own name for this one is the old release's.
fresh noble
install true
mv "$ours" "${ours%noble.sources}jammy.sources"
sed -i 's/^Types: deb$/Enabled: no\n&/' "${ours%noble.sources}jammy.sources"
rm -f "$pin" "$root"/etc/flag.pinned
upgrade
holds 'an upgrade after one of the system, the pin deleted before 0.9.3' "$mark
$entry" none
fresh noble
install true
mv "$ours" "${ours%noble.sources}jammy.sources"
sed -i 's/^Types: deb$/Enabled: no\n&/' "${ours%noble.sources}jammy.sources"
upgrade
holds 'an upgrade after one of the system' "$mark
$entry" "$mark
$pins"
expect 'and the old source is gone' "$(ls "$sources")" "$(basename "$ours")"

fresh jammy
install true
holds 'a release the PPA does not build for' none none
expect 'and no question is asked there' "$(sh "$root/config" configure)" ''
# The system is upgraded to one that it builds for, where the question comes for the first time.
printf 'VERSION_CODENAME=noble\n' >"$root/etc/os-release"
expect 'the question of the upgrade' "$(sh "$root/config" 2>&1)" asked
upgrade
holds 'Yes to it is carried out' "$mark
$entry" "$mark
$pins"
rm -f "$ours"
upgrade
holds 'once' none none

if [ "$fail" -eq 0 ]; then
  printf 'check_ppa_files: every check passed\n'
fi
exit "$fail"
