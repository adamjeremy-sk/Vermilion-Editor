#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Tests tools/package_sources.sh and tools/package_upload.sh, with stand-ins for both services.
set -u -o pipefail

# Usage: package_upload_test.sh SOURCE_DIR
# The recipes are filled in from a copy of SOURCE_DIR's for a made-up version; copr-cli, osc and
# rpmbuild on PATH are stand-ins that write down what they are asked. Nothing leaves the computer.
# Exits 77 (a skip) outside the repository: the source tarball has no debian folder, and a package
# that is being built has another one.

if [ "$#" -ne 1 ]; then
  printf 'usage: package_upload_test.sh SOURCE_DIR\n'
  exit 2
fi
source=$(CDPATH='' cd "$1" && pwd -P) || exit 2
if [ ! -f "$source/debian/changelog" ] || [ ! -e "$source/.git" ]; then
  printf 'SKIP not the repository\n'
  exit 77
fi
tmp=$(mktemp -d) || exit 2
trap 'rm -rf "$tmp"' EXIT
fail=0
expect() {
  if [ "$2" = "$3" ]; then
    printf 'ok   %s\n' "$1"
  else
    printf 'FAIL %s\n--- got\n%s\n--- wanted\n%s\n' "$1" "$2" "$3"
    fail=1
  fi
}

# --- the recipes ---
tree="$tmp/tree"
mkdir -p "$tree/tools" "$tmp/bin" "$tmp/home/.config/osc" "$tmp/state"
cp "$source"/tools/package_*.sh "$tree/tools/"
cp -r "$source/packaging" "$source/debian" "$tree/"
entry='vermilion (9.9.9~beta1-1) noble; urgency=medium

  * A test.

 -- Tester <test@example.invalid>  Fri, 02 Jan 2099 03:04:05 -0600
'
printf '%s\n' "$entry" | cat - "$source/debian/changelog" >"$tree/debian/changelog"
named=vermilion-9.9.9-beta1
mkdir "$tmp/$named" && printf 'one\n' >"$tmp/$named/README.md"
tar -czf "$tmp/$named-source.tar.gz" -C "$tmp" "$named"
sum=$(sha256sum "$tmp/$named-source.tar.gz" | cut -d ' ' -f 1)
"$tree/tools/package_sources.sh" "$tmp/$named-source.tar.gz" "$tmp/out" >"$tmp/sources.txt" 2>&1
expect 'the sources: exit 0' "$?" 0
cat "$tmp/sources.txt"
expect 'the .spec: its version and its source' \
  "$(grep -E '^(Version|Source0):' "$tmp/out/vermilion.spec" | sed 's/  */ /' | tr '\n' ' ')" \
  "Version: 9.9.9~beta1 Source0: https://github.com/adamjeremy-sk/Vermilion-Editor/releases/download/v9.9.9-beta1/$named-source.tar.gz "
expect 'the .spec: its date' "$(grep -c '^\* Fri Jan 02 2099 .* - 9.9.9~beta1-1$' "$tmp/out/vermilion.spec")" 1
expect 'the PKGBUILD: its version and its sum' \
  "$(sed -n 's/^pkgver=//p; s/^sha256sums=//p' "$tmp/out/PKGBUILD" | tr '\n' ' ')" "9.9.9beta1 ($sum) "
expect 'no mark is left' "$(grep -cE '@[A-Z0-9]+@' "$tmp/out/vermilion.spec" "$tmp/out/PKGBUILD" | tr '\n' ' ')" \
  "$tmp/out/vermilion.spec:0 $tmp/out/PKGBUILD:0 "
if command -v dpkg-source >/dev/null 2>&1; then
  dpkg-source -x "$tmp/out/vermilion_9.9.9~beta1-1~debian.1.dsc" "$tmp/debian" >/dev/null 2>&1
  expect "Debian's package: the release's bytes" \
    "$(sha256sum "$tmp/out/vermilion_9.9.9~beta1.orig.tar.gz" | cut -d ' ' -f 1)" "$sum"
  expect "Debian's package: nothing of the PPA" \
    "$(grep -rliE 'debconf|launchpad|ppa-signing' "$tmp/debian/debian" --include=control --include=rules; ls "$tmp/debian/debian" | grep -E '^(postinst|postrm|config|templates|po)$')" ""
fi
"$tree/tools/package_sources.sh" "$tmp/$named-source.tar.gz" "$tmp/out" >/dev/null 2>&1
expect 'a folder that is there is refused' "$?" 1
cp "$tmp/$named-source.tar.gz" "$tmp/vermilion-9.9.8-source.tar.gz"
"$tree/tools/package_sources.sh" "$tmp/vermilion-9.9.8-source.tar.gz" "$tmp/out2" >/dev/null 2>&1
expect 'a version that debian/changelog does not start with is refused' "$? $(ls "$tmp/out2" 2>/dev/null)" "1 "

# --- the services ---
export STUB="$tmp/state" HOME="$tmp/home" PATH="$tmp/bin:$PATH" VERMILION_PACKAGES_POLL=0
cat >"$tmp/bin/rpmbuild" <<'EOF'
#!/usr/bin/env bash
printf 'rpmbuild %s\n' "$1" >>"$STUB/log"
while [ "$#" -gt 0 ]; do case "$1" in "_srcrpmdir "*) dir=${1#_srcrpmdir } ;; esac; shift; done
mkdir -p "$dir" && : >"$dir/vermilion-9.9.9~beta1-1.src.rpm"
EOF
cat >"$tmp/bin/copr-cli" <<'EOF'
#!/usr/bin/env bash
printf 'copr-cli %s\n' "$*" >>"$STUB/log"
case "$1" in
whoami) cat "$STUB/copr-user" ;;
list) [ ! -f "$STUB/copr-project" ] || printf 'Name: vermilion\n  Description: x\n' ;;
create) touch "$STUB/copr-project" ;;
build) [ -f "${*: -1}" ] && printf 'Uploading\nBuild was added to vermilion\nCreated builds: 777\n' ;;
watch-build) [ "$2" = 777 ] && [ ! -f "$STUB/copr-fails" ] ;;
esac
EOF
cat >"$tmp/bin/osc" <<'EOF'
#!/usr/bin/env bash
printf 'osc %s\n' "$(printf '%s ' "$@" | sed "s#$TMPDIR[^ ]*/##g")" >>"$STUB/log"
case "$1" in
meta) cp "$4" "$STUB/$2.xml" ;;
checkout) mkdir -p "$3/.osc" && printf 'old\n' >"$3/vermilion-9.9.8-source.tar.gz" ;;
status) [ -f "$STUB/same" ] || echo 'M    vermilion.spec' ;;
commit) ls >"$STUB/committed" ;;
results)
  # As osc 1.x: names of columns with commas between them, and every answer in quotes.
  [ "$3 $4" = '--format repository,arch,state,dirty,code' ] || exit 2
  # The first answer comes before the builds have begun.
  if [ ! -f "$STUB/asked" ]; then touch "$STUB/asked"; echo '"Debian_13","x86_64","building","False","building"'; exit 0; fi
  echo '"openSUSE_Tumbleweed","x86_64","published","False","succeeded"'
  if [ -f "$STUB/obs-fails" ]; then echo '"Debian_13","x86_64","published","False","failed"'
  else echo '"Debian_13","x86_64","published","False","succeeded"'; fi ;;
esac
EOF
chmod +x "$tmp/bin"/*
export TMPDIR="$tmp"
echo adamjeremy-sk >"$STUB/copr-user"
upload() { "$tree/tools/package_upload.sh" "$@" >"$tmp/said" 2>&1; }
calls() { cut -d ' ' -f 1-2 "$STUB/log" | tr '\n' ',' && rm -f "$STUB/log"; }

upload --ready x
expect 'nothing is set up' "$? $(cat "$tmp/said")" "0 "
upload "$tmp/out"
expect 'without a token nothing is sent' "$? $([ -f "$STUB/log" ] && cat "$STUB/log")" "1 "
touch "$HOME/.config/copr"
upload --ready
expect 'Copr alone is set up' "$(cat "$tmp/said")" copr
upload "$tmp/out"
expect 'the second service is looked at before anything is sent to the first' "$? $(calls)" \
  "1 copr-cli whoami,"
touch "$HOME/.config/osc/oscrc"
upload --dry-run "$tmp/out"
expect 'a dry run sends nothing' "$? $(calls)" "0 copr-cli whoami,osc api,rpmbuild -bs,"
upload "$tmp/out"
expect 'the first upload: exit 0' "$?" 0
expect 'the first upload makes both projects and waits' "$(calls)" \
  "copr-cli whoami,osc api,rpmbuild -bs,copr-cli list,copr-cli create,copr-cli build,osc meta,osc meta,osc meta,osc checkout,osc addremove,osc status,osc commit,copr-cli watch-build,osc results,osc results,"
expect "the Open Build Service's files: this version's, without the PKGBUILD" \
  "$(tr '\n' ' ' <"$STUB/committed")" "$(CDPATH='' cd "$tmp/out" && ls | grep -v PKGBUILD | tr '\n' ' ')"
if command -v xmllint >/dev/null 2>&1; then
  xmllint --noout "$STUB/prj.xml" "$STUB/pkg.xml"
  expect 'the descriptions are XML' "$?" 0
fi
expect 'the project says which of two packages it takes' "$(cat "$STUB/prjconf.xml")" 'Prefer: libjpeg62-turbo-dev'
expect 'the project builds for three systems' "$(grep -c '<repository name=' "$STUB/prj.xml")" 3
upload "$tmp/out" copr
expect 'the next upload changes the project that is there' "$? $(calls)" \
  "0 copr-cli whoami,rpmbuild -bs,copr-cli list,copr-cli modify,copr-cli build,copr-cli watch-build,"
touch "$STUB/copr-fails" "$STUB/obs-fails"
upload "$tmp/out" copr
expect 'a Copr build that fails' "$? $(grep -c 'a Copr build did not succeed' "$tmp/said")" "1 1"
upload "$tmp/out" obs
expect 'an Open Build Service build that fails' "$? $(grep -c 'a build did not succeed' "$tmp/said")" "1 1"
touch "$STUB/same" && rm -f "$STUB/obs-fails" "$STUB/asked" "$STUB/log"
upload "$tmp/out" obs
expect 'the same files again: what failed is built again' "$? $(grep -c '^osc rebuild --failed home:' "$STUB/log") $(grep -c 'osc commit' "$STUB/log")" \
  "0 1 0"
echo somebody >"$STUB/copr-user" && rm -f "$STUB/log"
upload "$tmp/out" copr
expect "somebody else's token" "$? $(calls)" "1 copr-cli whoami,"
upload "$tmp/out" launchpad
expect 'a service that is not known' "$?" 2

[ "$fail" -eq 0 ] && printf 'all passed\n'
exit "$fail"
