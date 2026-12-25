#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Tries Vermilion's package for another system on this desktop, in a Distrobox container.
set -u -o pipefail

# Usage: try_package.sh SYSTEM [PACKAGE] | --remove SYSTEM
# SYSTEM is fedora, tumbleweed, leap or debian. The first run makes the container (it downloads the
# system's image, some hundred megabytes); every run installs the newest package, from the file
# PACKAGE or, without one, from Copr or the Open Build Service as a person of that system would, and
# starts the editor. --remove deletes the container and its home.
# The container has a home of its own (~/.local/share/vermilion-try/SYSTEM) and the editor a D-Bus
# session of its own, so it meets neither your settings nor a Vermilion that is open here. Needs
# distrobox and podman (sudo apt install distrobox podman).

usage() {
  printf 'usage: try_package.sh SYSTEM [PACKAGE] | --remove SYSTEM\n'
  printf 'SYSTEM: fedora, tumbleweed, leap, debian\n'
  exit 2
}
die() {
  printf 'try_package: %s\n' "$*" >&2
  exit 1
}

remove=0
if [ "${1-}" = --remove ]; then
  remove=1 && shift
fi
[ "$#" -ge 1 ] && [ "$#" -le 2 ] || usage
system=$1
package=
if [ "$#" -eq 2 ]; then
  package=$(realpath -e "$2" 2>/dev/null) || die "$2 is not there"
fi
obs=https://download.opensuse.org/repositories/home:/adamjeremy-sk:/vermilion
case $system in
fedora)
  image=registry.fedoraproject.org/fedora:45
  if [ -n "$package" ]; then
    install="sudo dnf -y install '$package' dbus-daemon"
  else
    install='sudo dnf -y install dnf-plugins-core dbus-daemon &&
      sudo dnf -y copr enable adamjeremy-sk/vermilion && sudo dnf -y install --refresh vermilion'
  fi
  ;;
tumbleweed | leap)
  image=registry.opensuse.org/opensuse/tumbleweed:latest
  name=openSUSE_Tumbleweed
  if [ "$system" = leap ]; then
    image=registry.opensuse.org/opensuse/leap:16.0
    name=openSUSE_Leap_16.0
  fi
  if [ -n "$package" ]; then
    install="sudo zypper -n install --allow-unsigned-rpm '$package' dbus-1-daemon"
  else
    install="{ sudo zypper lr vermilion >/dev/null 2>&1 || sudo zypper addrepo '$obs/$name' vermilion; } &&
      sudo zypper -n --gpg-auto-import-keys refresh && sudo zypper -n install vermilion dbus-1-daemon"
  fi
  ;;
debian)
  image=docker.io/library/debian:13
  if [ -n "$package" ]; then
    install="sudo apt-get update && sudo apt-get install -y '$package' dbus-daemon"
  else
    install="sudo apt-get update && sudo apt-get install -y curl dbus-daemon &&
      curl -fsSL '$obs/Debian_13/Release.key' | sudo tee /etc/apt/trusted.gpg.d/vermilion.asc >/dev/null &&
      echo 'deb $obs/Debian_13/ /' | sudo tee /etc/apt/sources.list.d/vermilion.list >/dev/null &&
      sudo apt-get update && sudo apt-get install -y vermilion"
  fi
  ;;
*) usage ;;
esac
command -v distrobox >/dev/null 2>&1 || die 'distrobox is not installed: sudo apt install distrobox podman'
box="vermilion-$system"
own="$HOME/.local/share/vermilion-try/$system"

if [ "$remove" -eq 1 ]; then
  distrobox rm --force "$box" || die "the container $box was not removed"
  rm -rf "$own"
  printf 'removed: %s and %s\n' "$box" "$own"
  exit 0
fi

if ! distrobox list --no-color | awk -F '|' '{ gsub(/ /, "", $2); print $2 }' | grep -qx "$box"; then
  mkdir -p "$own" || exit 1
  distrobox create --yes --name "$box" --image "$image" --home "$own" || die "no container $box"
fi
distrobox enter "$box" -- sh -c "$install" || die 'the package was not installed'
printf '\nVermilion of %s starts now; close its window to come back here.\n' "$system"
# The host's folders for settings and state, where they are named, would be shared.
distrobox enter "$box" -- env -u XDG_CONFIG_HOME -u XDG_STATE_HOME -u XDG_DATA_HOME -u XDG_CACHE_HOME \
  dbus-run-session -- vermilion
