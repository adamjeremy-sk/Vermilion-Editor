#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Hands a release's recipes to Copr (Fedora, RHEL 10) and the Open Build Service (openSUSE, Debian).
set -u -o pipefail

# Usage: package_upload.sh [--dry-run|--ready] SOURCES [copr] [obs]
# SOURCES is a folder that tools/package_sources.sh wrote; both services without a name. Each
# project is made when it is not there yet, gets the systems listed below, and builds for each of
# them; the script waits for the builds and ends with exit 1 when one fails. Both services sign and
# publish what was built, so a person's system finds the new version by itself.
#   copr  needs copr-cli with its token in ~/.config/copr, and rpmbuild
#   obs   needs osc 1.0 or newer (pipx install osc) with its sign-in in ~/.config/osc/oscrc
# --dry-run checks the tools and the tokens and writes the source package, and sends nothing.
# --ready prints which of the services are set up on this computer, and does nothing else (SOURCES
# is not read then). VERMILION_PACKAGES_WAIT is the longest wait for the builds in seconds (3600).

owner=adamjeremy-sk
project=vermilion
chroots='fedora-44-x86_64 fedora-45-x86_64 epel-10-x86_64'
obs_project="home:$owner:$project"
# The name a person's system adds, the project and the repository it is built on.
repositories='openSUSE_Tumbleweed openSUSE:Factory snapshot
openSUSE_Leap_16.0 openSUSE:Leap:16.0 standard
Debian_13 Debian:13 standard'
# The service builds nothing while two packages could give what is needed: which one it takes.
prefer='libjpeg62-turbo-dev' # Debian's libjpeg-dev
wait=${VERMILION_PACKAGES_WAIT:-3600}

die() {
  printf 'package_upload: %s\n' "$*" >&2
  exit 1
}
usage() {
  printf 'usage: package_upload.sh [--dry-run|--ready] SOURCES [copr] [obs]\n'
  exit 2
}
has() { command -v "$1" >/dev/null 2>&1; }

ready_copr() { has copr-cli && has rpmbuild && [ -f "$HOME/.config/copr" ]; }
ready_obs() { has osc && { [ -f "$HOME/.config/osc/oscrc" ] || [ -f "$HOME/.oscrc" ]; }; }

check_copr() {
  local who
  ready_copr || die 'Copr is not set up: copr-cli, rpmbuild, and the token in ~/.config/copr'
  who=$(copr-cli whoami 2>&1) || die "Copr does not take the token (it lasts half a year): $who"
  [ "$who" = "$owner" ] || die "the Copr token is $who's, not $owner's"
}

check_obs() {
  ready_obs || die 'the Open Build Service is not set up: osc and ~/.config/osc/oscrc'
  osc api "/person/$owner" >/dev/null 2>"$work/obs" ||
    die "the Open Build Service does not answer $owner: $(cat "$work/obs")"
}

send_copr() {
  local srpm args=() chroot said build
  rpmbuild -bs --define "_sourcedir $sources" --define "_srcrpmdir $work/srpm" \
    --define "_topdir $work" "$sources/vermilion.spec" >"$work/rpmbuild" 2>&1 ||
    die "rpmbuild: $(cat "$work/rpmbuild")"
  srpm=$(ls "$work"/srpm/vermilion-*.src.rpm) || die 'rpmbuild wrote no source package'
  printf 'copr: %s\n' "$(basename "$srpm")"
  [ "$dry" -eq 0 ] || return 0
  for chroot in $chroots; do args+=(--chroot "$chroot"); done
  said=$(copr-cli list "$owner") || die "copr-cli list: $said"
  if grep -qx "Name: $project" <<<"$said"; then
    copr-cli modify "${args[@]}" "$project" || die 'copr-cli modify'
  else
    copr-cli create "${args[@]}" --enable-net off --unlisted-on-hp off \
      --description 'Vermilion Editor: a light, fast text and code editor for Linux.' \
      --instructions "sudo dnf copr enable $owner/$project && sudo dnf install vermilion" \
      "$project" || die 'copr-cli create'
  fi
  said=$(copr-cli build --nowait "$project" "$srpm") || die "copr-cli build: $said"
  printf '%s\n' "$said"
  build=$(sed -n 's/^Created builds: *//p' <<<"$said")
  [ -n "$build" ] || die 'Copr named no build'
  printf '%s\n' "$build" >"$work/copr-build"
}

obs_meta() {
  local name project repository
  printf '<project name="%s">\n  <title>Vermilion Editor</title>\n' "$obs_project"
  printf '  <description>A light, fast text and code editor for Linux.</description>\n'
  printf '  <person userid="%s" role="maintainer"/>\n' "$owner"
  while read -r name project repository; do
    printf '  <repository name="%s">\n    <path project="%s" repository="%s"/>\n' \
      "$name" "$project" "$repository"
    printf '    <arch>x86_64</arch>\n  </repository>\n'
  done <<<"$repositories"
  printf '</project>\n'
}

send_obs() {
  local tree="$work/obs-tree" file
  obs_meta >"$work/project.xml"
  printf 'obs: %s, for %s\n' "$obs_project" "$(cut -d ' ' -f 1 <<<"$repositories" | tr '\n' ' ')"
  [ "$dry" -eq 0 ] || return 0
  osc meta prj -F "$work/project.xml" "$obs_project" || die 'osc meta prj'
  printf 'Prefer: %s\n' "$prefer" >"$work/project.conf"
  osc meta prjconf -F "$work/project.conf" "$obs_project" || die 'osc meta prjconf'
  printf '<package name="%s" project="%s">\n  <title>Vermilion Editor</title>\n  <description>%s</description>\n</package>\n' \
    "$project" "$obs_project" 'A light, fast text and code editor for Linux.' >"$work/package.xml"
  osc meta pkg -F "$work/package.xml" "$obs_project" "$project" || die 'osc meta pkg'
  osc checkout -o "$tree" "$obs_project" "$project" || die 'osc checkout'
  # The files of the version before go; .osc is osc's own.
  find "$tree" -maxdepth 1 -type f -delete
  # The PKGBUILD stays here: the Arch User Repository is Arch's place (LB-33).
  for file in "$sources"/*; do
    [ "$(basename "$file")" = PKGBUILD ] || cp "$file" "$tree/" || die "copying $file"
  done
  (cd "$tree" && osc addremove) || die 'osc addremove'
  if [ -n "$(cd "$tree" && osc status)" ]; then
    (cd "$tree" && osc commit -m "Vermilion Editor $version") || die 'osc commit'
  else
    # The same files again, after a build that failed for a reason of the service's own.
    printf 'obs: the files are there already; what failed is built again\n'
    osc rebuild --failed "$obs_project" "$project" || die 'osc rebuild'
  fi
}

wait_copr() {
  timeout "$wait" copr-cli watch-build "$(cat "$work/copr-build")" ||
    die "a Copr build did not succeed: https://copr.fedorainfracloud.org/coprs/$owner/$project/builds/"
  printf 'copr: every build succeeded\n'
}

# The service needs a moment before it knows that there is something to build, and still gives the
# results of the version before. So the end counts once a build was seen under way, or after ten
# looks.
wait_obs() {
  local end=$((SECONDS + wait)) results pending looks=0
  while :; do
    looks=$((looks + 1))
    sleep "${VERMILION_PACKAGES_POLL:-30}"
    # "openSUSE_Leap_16.0","x86_64","building","False","building"
    results=$(osc results --csv --format repository,arch,state,dirty,code \
      "$obs_project" "$project") || die 'osc results'
    results=$(tr -d '"' <<<"$results" | tr ',' '|')
    pending=$(awk -F '|' 'NF >= 5 && ($4 == "True" || $5 !~ /^(succeeded|failed|unresolvable|broken|excluded|disabled)$/)' \
      <<<"$results")
    if [ -n "$pending" ]; then
      looks=10
    elif [ -n "$results" ] && [ "$looks" -ge 10 ]; then
      break
    fi
    [ "$SECONDS" -lt "$end" ] || die "the builds had not ended after $wait s: $results"
  done
  printf '%s\n' "$results"
  ! awk -F '|' '$5 != "succeeded"' <<<"$results" | grep -q . ||
    die "a build did not succeed: https://build.opensuse.org/package/show/$obs_project/$project"
  printf 'obs: every build succeeded\n'
}

dry=0
case "${1-}" in
--ready)
  for service in copr obs; do "ready_$service" && printf '%s\n' "$service"; done
  exit 0
  ;;
--dry-run) dry=1 && shift ;;
esac
[ "$#" -ge 1 ] || usage
sources=$(CDPATH='' cd "$1" 2>/dev/null && pwd -P) || die "$1 is no folder"
shift
[ -f "$sources/vermilion.spec" ] || die "$sources holds no vermilion.spec"
version=$(sed -n 's/^Version: *//p' "$sources/vermilion.spec")
[ "$#" -gt 0 ] || set -- copr obs
for service in "$@"; do
  [ "$service" = copr ] || [ "$service" = obs ] || usage
done
work=$(mktemp -d "${TMPDIR:-/tmp}/vermilion-upload.XXXXXX") || exit 2
trap 'rm -rf "$work"' EXIT
# All of them are looked at before the first thing is sent.
for service in "$@"; do "check_$service"; done
for service in "$@"; do "send_$service"; done
if [ "$dry" -eq 1 ]; then
  printf 'dry run: nothing sent\n'
  exit 0
fi
for service in "$@"; do "wait_$service"; done
