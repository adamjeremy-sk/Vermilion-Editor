#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Builds and tries the package of the system it runs on: for a container that is thrown away.
set -u -o pipefail

# Usage: build_package.sh SOURCES OUT, as root, in a fresh container of Debian, Fedora, RHEL 10 (or
# Rocky, Alma), openSUSE or Arch
# SOURCES is a folder that tools/package_sources.sh wrote. An ordinary user builds the package from
# its recipe, which runs every test; then it is checked (lintian, rpmlint, namcap), installed,
# started for its version and removed again. The packages and the build's log go to OUT. Any step
# that fails ends the run with exit 1; what the checkers say is printed, and stops nothing.
# It changes the system it runs on: it installs, and it makes the user "builder". So it runs only
# where a container's own file is there (/.dockerenv, /run/.containerenv) or CONTAINER=1 says so.

if [ "$#" -ne 2 ]; then
  printf 'usage: build_package.sh SOURCES OUT\n'
  exit 2
fi
sources=$(CDPATH='' cd "$1" && pwd -P) || exit 2
mkdir -p "$2" && out=$(CDPATH='' cd "$2" && pwd -P) || exit 2
if [ ! -e /.dockerenv ] && [ ! -e /run/.containerenv ] && [ "${CONTAINER-}" != 1 ]; then
  printf 'build_package: this is no container; it would install packages here\n' >&2
  exit 2
fi
. /etc/os-release
export DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8
log="$out/build.log"

say() { printf '\n== %s\n' "$*"; }
die() {
  printf 'FAILED: %s\n' "$*"
  [ ! -s "$log" ] || { printf 'the end of %s:\n' "$log" && tail -n 40 "$log"; }
  exit 1
}
# Quiet unless it fails.
run() {
  local said
  said=$("$@" 2>&1) || {
    printf '%s\n' "$said" | tail -n 30
    die "$*"
  }
}
# The same for a step that fetches from a server, which may be out of reach for a while: three times,
# some minutes apart.
fetch() {
  local again
  for again in 60 180; do
    if (run "$@") >/dev/null 2>&1; then
      return 0
    fi
    say "trying again in $again seconds: $*"
    sleep "$again"
  done
  run "$@"
}
as_builder() { su builder -c "$1"; }

useradd -m builder 2>/dev/null || id builder >/dev/null 2>&1 || die 'no user "builder"'
home=$(eval echo ~builder)

debian() {
  local package
  fetch apt-get update
  fetch apt-get install -y --no-install-recommends dpkg-dev lintian
  as_builder "dpkg-source -x '$sources'/vermilion_*.dsc '$home/tree'" >/dev/null || die 'dpkg-source'
  fetch apt-get build-dep -y --no-install-recommends "$home/tree"
  say 'building, with the tests'
  as_builder "cd '$home/tree' && dpkg-buildpackage -b -us -uc -j$(nproc)" >"$log" 2>&1 || die 'the build'
  cp "$home"/*.deb "$out/"
  package=$(ls "$out"/vermilion_*.deb)
  say lintian
  lintian --no-tag-display-limit "$package"
  say 'installing'
  fetch apt-get install -y "$package"
  try_it
  run apt-get purge -y vermilion
}

rpm_family() {
  local package check='rpmlint'
  case $ID in
  opensuse*)
    fetch zypper -n ref
    fetch zypper -n install rpm-build rpmlint
    rpmspec -q --buildrequires "$sources/vermilion.spec" | sed 's/ >=.*//' >/tmp/needs || die rpmspec
    fetch xargs -d '\n' -a /tmp/needs zypper -n install --no-recommends
    ;;
  *)
    fetch dnf -y install dnf-plugins-core rpm-build
    if [ "$ID" != fedora ]; then
      run dnf config-manager --set-enabled crb
      fetch dnf -y install epel-release
    fi
    fetch dnf -y install rpmlint
    fetch dnf -y builddep "$sources/vermilion.spec"
    ;;
  esac
  say 'building, with the tests'
  as_builder "mkdir -p ~/rpmbuild/SOURCES && cp '$sources'/*-source.tar.gz ~/rpmbuild/SOURCES/ &&
    rpmbuild -ba '$sources/vermilion.spec'" >"$log" 2>&1 || die 'the build'
  cp "$home"/rpmbuild/RPMS/*/*.rpm "$home"/rpmbuild/SRPMS/*.rpm "$out/"
  package=$(ls "$out"/vermilion-[0-9]*.x86_64.rpm)
  say rpmlint
  $check "$package"
  say 'installing'
  case $ID in
  opensuse*) fetch zypper -n install --allow-unsigned-rpm "$package" ;;
  *) fetch dnf -y install "$package" ;;
  esac
  try_it
  run rpm -e vermilion
}

arch() {
  local package
  fetch pacman -Syu --noconfirm --needed base-devel namcap
  # The recipe's own lists; it defines nothing else when it is read.
  (
    . "$sources/PKGBUILD"
    printf '%s\n' "${depends[@]}" "${makedepends[@]}" "${checkdepends[@]}"
  ) >/tmp/needs
  fetch xargs -a /tmp/needs pacman -S --noconfirm --needed
  as_builder "mkdir ~/package && cp '$sources'/PKGBUILD '$sources'/*-source.tar.gz ~/package/" ||
    die 'copying the recipe'
  say 'building, with the tests'
  as_builder "cd ~/package && MAKEFLAGS=-j$(nproc) CTEST_PARALLEL_LEVEL=$(nproc) makepkg" >"$log" 2>&1 || die 'the build'
  cp "$home"/package/*.pkg.tar.zst "$out/"
  package=$(ls "$out"/vermilion-editor-[0-9]*.pkg.tar.zst)
  say namcap
  namcap "$sources/PKGBUILD" "$package"
  say 'installing'
  fetch pacman -U --noconfirm "$package"
  try_it
  run pacman -R --noconfirm vermilion-editor
}

# The installed program, without a display: its version is the recipe's.
try_it() {
  local named
  named=$(basename "$(ls "$sources"/vermilion-*-source.tar.gz)" -source.tar.gz)
  say "$(vermilion --version)"
  [ "$(vermilion --version)" = "Vermilion Editor $(sed 's/-/~/' <<<"${named#vermilion-}")" ] ||
    die "the installed program is not $named"
  as_builder 'vermilion --make-default' || die 'vermilion --make-default'
}

say "$PRETTY_NAME"
case $ID in
debian | ubuntu) debian ;;
fedora | rhel | rocky | almalinux | centos | opensuse*) rpm_family ;;
arch) arch ;;
*) die "no recipe for $ID" ;;
esac
grep -aE '[0-9]+% tests passed' "$log"
[ -z "$(command -v vermilion)" ] || die 'the program is still there after the removal'
left=$(find /usr /etc /var/lib -xdev -iname '*vermilion*' -not -path '*/rpm/*' 2>/dev/null)
[ -z "$left" ] || die "left after the removal: $left"
say "every step passed on $PRETTY_NAME"
