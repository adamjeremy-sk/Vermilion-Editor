#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Fills the website's download table with the exact sizes of a published release, and checks it.
set -u -o pipefail

# Usage: site_sizes.sh SITE_DIR
#        site_sizes.sh --names TAG SITE_DIR
# The release is the one the table names (data-release="vTAG" in SITE_DIR/download.html). Every
# element data-size-of="FILE" gets the size of that file of the release, and every element
# data-program-size-of="FILE.tar.gz" the size of the program bin/vermilion inside that archive, in
# place, in SITE_DIR's pages. It stops with a message, and changes nothing more, when:
#   - the pages name no release, or more than one;
#   - a download link of a page names another release, or a file the release does not hold;
#   - a page has neither a Status box nor a Download box, a Status box does not lead to the news of
#     that release, a Download box does not name it, two boxes of one kind differ, or news.html has
#     no item of that release;
#   - a size is left unfilled.
# A translated page (tools/site_languages.py) has these boxes in its own words: they only have to name
# the version, and its sizes are written the way its language writes them.
# --names checks only that the pages name the release TAG in all these places, before it exists:
# tools/release.sh runs it before a release starts, so a site not yet updated stops it there.
# The release's files come from GitHub through `gh` (GH_TOKEN set). For a test, SITE_SIZES_ASSETS
# names a file of "NAME SIZE" lines and SITE_SIZES_DOWNLOADS a folder holding the archives.

die() {
  printf 'site_sizes: %s\n' "$*" >&2
  exit 1
}

want=
if [ "${1-}" = --names ] && [ "$#" -eq 3 ]; then
  want=$2
  shift 2
fi
if [ "$#" -ne 1 ] || [ ! -f "$1/download.html" ]; then
  printf 'usage: site_sizes.sh [--names TAG] SITE_DIR (a folder holding download.html)\n' >&2
  exit 2
fi
site=$1
# Every page in the site's frame (its <main id="main"), the folders' too; the forwarding pages
# at the addresses of before the move (tools/site_docs.py, 2026-12-12) have none.
mapfile -t pages < <(grep -rl --include='*.html' '<main id="main"' "$site" | LC_ALL=C sort)
[ "${#pages[@]}" -gt 0 ] || die "$site holds no page"

# The release named by the table.
mapfile -t tags < <(grep -ho 'data-release="[^"]*"' "${pages[@]}" | sed 's/^data-release="//; s/"$//' | sort -u)
[ "${#tags[@]}" -eq 1 ] || die "the pages must name exactly one release (data-release), found ${#tags[@]}"
tag=${tags[0]}
case $tag in
  v[0-9]*) ;;
  *) die "the release '$tag' is not a version tag" ;;
esac
[ -z "$want" ] || [ "$tag" = "$want" ] || die "the website names the release $tag, not $want"

work=$(mktemp -d) || die "no temporary folder"
trap 'rm -rf "$work"' EXIT

# The addresses of the release's files, in links and in commands (wget). The manual writes VERSION
# where the reader puts a number: such an address names no release.
download_links() {
  grep -hoE 'https://[^"<[:space:]]*/releases/download/[^"<[:space:]]*' "${pages[@]}" |
    grep -vF '/releases/download/vVERSION/' | sort -u
}

# Every download link names this release.
while IFS= read -r link; do
  rest=${link#*/releases/download/}
  link_tag=${rest%%/*}
  [ "$link_tag" = "$tag" ] || die "a link names the release $link_tag, not $tag: $link"
done < <(download_links)

# Every page names this release in the boxes at its right: Status, which leads to the release's own
# page (tools/site_docs.py makes it from news.html), or Download, or both. All boxes of one kind are
# the same. A page in a folder reaches the site's root through ../, and 404.html, which answers at any
# address, through /, so each box is compared without that.
box_of() {
  awk -v start="<section class=\"box $1\"" 'index($0, start), /<\/section>/' "$2" |
    sed -E 's#(href|src)="(\.\./)+#\1="#g; s#(href|src)="/([^/])#\1="\2#g'
}
translated=()
for page in "${pages[@]}"; do
  rel=${page#"$site"/}
  if ! grep -q '^<html lang="en"' "$page"; then
    translated+=("$page")
  fi
  boxes=0
  for kind in status get; do
    box=$work/$kind.${rel//\//__}
    box_of "$kind" "$page" >"$box"
    if [ ! -s "$box" ]; then
      rm "$box"
      continue
    fi
    boxes=$((boxes + 1))
    grep -qF "${tag#v}" "$box" || die "the $kind box of $rel does not name ${tag#v}"
    if ! grep -q '^<html lang="en"' "$page"; then
      rm "$box"
    elif [ "$kind" = status ]; then
      grep -qF "href=\"news/$tag.html\"" "$box" ||
        die "the status box of $rel does not lead to the news of $tag"
    fi
  done
  [ "$boxes" -gt 0 ] || die "$rel has no status box and no get box"
done
for kind in status get; do
  first=
  for box in "$work/$kind".*; do
    [ -e "$box" ] || die "no page has a $kind box"
    [ -n "$first" ] || first=$box
    cmp -s "$first" "$box" ||
      die "the $kind boxes of $(basename "$first" | cut -d. -f2- | sed 's#__#/#g') and $(basename "$box" | cut -d. -f2- | sed 's#__#/#g') differ"
  done
done
grep -q "id=\"$tag\"" "$site/news.html" 2>/dev/null || die "news.html has no item of $tag (id=\"$tag\")"

if [ -n "$want" ]; then
  printf 'site_sizes: %s names the release %s\n' "$site" "$tag"
  exit 0
fi

# The release's files: "NAME SIZE" lines.
if [ -n "${SITE_SIZES_ASSETS:-}" ]; then
  cp "$SITE_SIZES_ASSETS" "$work/assets" || die "cannot read $SITE_SIZES_ASSETS"
else
  gh release view "$tag" --json assets --jq '.assets[] | "\(.name) \(.size)"' >"$work/assets" ||
    die "the release $tag cannot be read from GitHub (is it published?)"
fi
[ -s "$work/assets" ] || die "the release $tag holds no files"

size_of() {
  awk -v n="$1" '$1 == n { print $2; found = 1 } END { exit !found }' "$work/assets"
}

# 387128 -> "387 kB", 1307260 -> "1.3 MB", 290 -> "290 bytes" (decimal units, as Ubuntu shows them).
human() {
  awk -v b="$1" 'BEGIN {
    if (b < 1000) printf "%d bytes", b
    else if (b < 1000000) printf "%d kB", int(b / 1000 + 0.5)
    else printf "%.1f MB", b / 1000000
  }'
}

# Every download link names a file of the release.
while IFS= read -r link; do
  name=${link#*/releases/download/*/}
  size_of "$name" >/dev/null || die "the release $tag holds no file $name (linked from the site)"
done < <(download_links)

# The sizes of the files.
regex_of() {
  printf '%s' "$1" | sed 's/[][\.*^$/|]/\\&/g'
}
while IFS= read -r name; do
  bytes=$(size_of "$name") || die "the release $tag holds no file $name (a size the table shows)"
  shown=$(human "$bytes")
  re=$(regex_of "$name")
  sed -i -E "s|(data-size-of=\"$re\"[^>]*>)[^<]*<|\\1$shown<|g" "${pages[@]}" || die "cannot write the pages"
done < <(grep -ho 'data-size-of="[^"]*"' "${pages[@]}" | sed 's/^data-size-of="//; s/"$//' | sort -u)

# The size of the program inside each archive the table names.
while IFS= read -r name; do
  size_of "$name" >/dev/null || die "the release $tag holds no file $name (a program size the table shows)"
  if [ -n "${SITE_SIZES_DOWNLOADS:-}" ]; then
    archive=$SITE_SIZES_DOWNLOADS/$name
  else
    gh release download "$tag" --pattern "$name" --dir "$work" || die "cannot download $name"
    archive=$work/$name
  fi
  bytes=$(tar -tvzf "$archive" | awk '$6 ~ /^[^\/]+\/bin\/vermilion$/ { print $3 }') ||
    die "cannot list $name"
  [ -n "$bytes" ] || die "$name holds no bin/vermilion"
  shown=$(human "$bytes")
  re=$(regex_of "$name")
  sed -i -E "s|(data-program-size-of=\"$re\"[^>]*>)[^<]*<|\\1$shown<|g" "${pages[@]}" ||
    die "cannot write the pages"
done < <(grep -ho 'data-program-size-of="[^"]*"' "${pages[@]}" | sed 's/^data-program-size-of="//; s/"$//' | sort -u)

# Every size element now holds a size and nothing else.
all=$(cat "${pages[@]}" | grep -o -E 'data-(program-)?size-of="' | wc -l)
done_=$(cat "${pages[@]}" | grep -o -E 'data-(program-)?size-of="[^"]*"[^>]*>[0-9][0-9.]* (bytes|kB|MB)<' | wc -l)
[ "$all" -eq "$done_" ] || die "$((all - done_)) of $all sizes are still unfilled"
if grep -Hn -E 'data-(program-)?size-of=.*&ndash;' "${pages[@]}" >&2; then
  die "a line with a size still holds a placeholder"
fi

# All six languages write a decimal comma; French and Russian have units of their own.
for page in ${translated[@]+"${translated[@]}"}; do
  units=()
  case $(sed -n 's/^<html lang="\([^"]*\)".*/\1/p' "$page") in
    fr) units=(-e '/size-of="/s/>([0-9,]+) MB</>\1 Mo</g; /size-of="/s/>([0-9]+) kB</>\1 ko</g'
      -e '/size-of="/s/>([0-9]+) bytes</>\1 octets</g') ;;
    ru) units=(-e '/size-of="/s/>([0-9,]+) MB</>\1 МБ</g; /size-of="/s/>([0-9]+) kB</>\1 кБ</g'
      -e '/size-of="/s/>([0-9]+) bytes</>\1 байт</g') ;;
    de) units=(-e '/size-of="/s/>([0-9]+) bytes</>\1 Byte</g') ;;
    id) units=(-e '/size-of="/s/>([0-9]+) bytes</>\1 byte</g') ;;
  esac
  sed -i -E -e '/size-of="/s/>([0-9]+)\.([0-9]+) MB</>\1,\2 MB</g' ${units[@]+"${units[@]}"} "$page" ||
    die "cannot write $page"
done
printf 'site_sizes: %s filled from the release %s\n' "$site" "$tag"
