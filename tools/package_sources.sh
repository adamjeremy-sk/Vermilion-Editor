#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Writes what the Open Build Service, Copr and the AUR build a version's packages from.
set -u -o pipefail

# Usage: package_sources.sh SOURCE_TARBALL OUT
# SOURCE_TARBALL is a release's vermilion-VERSION-source.tar.gz (tools/source_tarball.sh's bytes);
# the recipes and debian/ come from this work tree. Writes into the new folder OUT:
#   vermilion.spec    packaging/rpm/vermilion.spec for VERSION, dated with the newest entry of
#                     debian/changelog: Copr's for Fedora and RHEL, the Open Build Service's for openSUSE
#   PKGBUILD          packaging/arch/PKGBUILD for VERSION, with the tarball's SHA-256
#   vermilion-VERSION-source.tar.gz, the tarball that both name
#   vermilion_VERSION.orig.tar.gz (the same bytes), vermilion_VERSION-1~debian.1.debian.tar.xz and
#   .dsc              the source package for Debian (needs dpkg-source; without it a NOTE says so)
# Debian's package is Ubuntu's without what belongs to the PPA: its question, its key, and the
# scripts that add and remove its apt source. In a recipe @VERSION@, @RPMDATE@ and @SHA256@ stand
# for what is filled in, @NAMED@ for the version as the file names have it. A pre-release's version, 1.0.0-beta1 in the tarball's name, is 1.0.0~beta1
# in the .spec and for Debian, and 1.0.0beta1 in the PKGBUILD, as each sorts it before 1.0.0.

if [ "$#" -ne 2 ]; then
  printf 'usage: package_sources.sh SOURCE_TARBALL OUT\n'
  exit 2
fi
tarball=$1
out=$2
root=$(CDPATH='' cd "$(dirname "$0")/.." && pwd -P) || exit 2

die() {
  printf 'package_sources: %s\n' "$1" >&2
  exit 1
}

file=$(basename "$tarball")
[[ $file =~ ^vermilion-([0-9]+\.[0-9]+\.[0-9]+(-(alpha|beta|rc)[0-9]+)?)-source\.tar\.gz$ ]] ||
  die "$file is not named vermilion-VERSION-source.tar.gz"
named=${BASH_REMATCH[1]}
version=${named/-/\~}
[ -f "$tarball" ] || die "$tarball does not exist"
[ ! -e "$out" ] || die "$out exists already"

entry=$(head -n 1 "$root/debian/changelog" | sed -n 's/^vermilion (\([^)]*\)-1) .*/\1/p')
[ "$entry" = "$version" ] || die "the newest entry of debian/changelog is $entry, not $version"
date=$(sed -n 's/^ -- .*>  //p' "$root/debian/changelog" | head -n 1)
rpm_date=$(LC_ALL=C date -d "$date" '+%a %b %d %Y' 2>/dev/null) || die "no date in debian/changelog: $date"
sum=$(sha256sum "$tarball" | cut -d ' ' -f 1)

mkdir -p "$out" || exit 1
cp "$tarball" "$out/$file" || exit 1

# fill RECIPE VERSION: the recipe with its marks filled in; a mark left over is an error.
fill() {
  local text
  text=$(sed -e "s/@VERSION@/$2/g" -e "s/@NAMED@/$named/g" -e "s/@RPMDATE@/$rpm_date/g" \
    -e "s/@SHA256@/$sum/g" "$root/packaging/$1") || return 1
  if printf '%s\n' "$text" | grep -n '@[A-Z0-9]*@'; then
    printf 'package_sources: a mark was left in %s\n' "$1" >&2
    return 1
  fi
  printf '%s\n' "$text" >"$out/$(basename "$1")"
}
fill rpm/vermilion.spec "$version" || exit 1
fill arch/PKGBUILD "${named/-/}" || exit 1

if ! command -v dpkg-source >/dev/null 2>&1; then
  printf 'NOTE dpkg-source is not installed: no source package for Debian\n'
  exit 0
fi
work=$(mktemp -d "${TMPDIR:-/tmp}/vermilion-packages.XXXXXX") || exit 2
trap 'rm -rf "$work"' EXIT
cp "$tarball" "$work/vermilion_$version.orig.tar.gz" || exit 1
tar -xzf "$tarball" -C "$work" || exit 1
tree="$work/vermilion-$named"
[ -d "$tree" ] || die "$file does not hold the folder vermilion-$named"
cp -r "$root/debian" "$tree/debian" || exit 1
(cd "$tree/debian" && rm -r config postinst postrm templates po ppa-signing-key.asc vermilion.install) ||
  exit 1
sed -i '/^ *po-debconf,$/d' "$tree/debian/control" || exit 1
sed -i "1s/.*/vermilion ($version-1~debian.1) unstable; urgency=medium/" "$tree/debian/changelog" || exit 1
if left=$(grep -rniE 'debconf|ppa-signing|launchpad' "$tree/debian/control" "$tree/debian/rules"); then
  die "something of the PPA is left: $left"
fi
(cd "$work" && dpkg-source --build "vermilion-$named" >"$work/log" 2>&1) || {
  cat "$work/log"
  die 'dpkg-source failed'
}
cp "$work/vermilion_$version.orig.tar.gz" "$work/vermilion_$version-1~debian.1.debian.tar.xz" \
  "$work/vermilion_$version-1~debian.1.dsc" "$out/" || exit 1
