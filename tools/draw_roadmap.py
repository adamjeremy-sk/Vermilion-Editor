#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
"""Draws docs/roadmap.md as a vertical timeline, light and dark.

Usage: draw_roadmap.py [--check]
Reads the sections of docs/roadmap.md whose items look like "- ☑ **Name**: note" (☑ done, ◐ under
way, ☐ to do) and writes docs/about/images/roadmap-light.svg and
roadmap-dark.svg. With --check it writes
nothing and exits 1 when a picture is not what the list says.
"""

import re
import sys
from pathlib import Path
from xml.sax.saxutils import escape

DOCS = Path(__file__).resolve().parent.parent / "docs"
WIDTH = 760
LINE = 34  # where the timeline runs
LEFT = 66  # of the boxes
BOX = 50
GAP = 10
HEAD = 58
MOST = {"name": 60, "note": 86}  # characters that fit into a box

LOOKS = {
    "light": {"text": "#222222", "muted": "#555555", "box": "#ffffff", "edge": "#d0d0d0",
              "line": "#cccccc", "accent": "#c9382a", "done": "#3d7a2a", "now": "#fff3ea"},
    "dark": {"text": "#e6e6e6", "muted": "#a8a8a8", "box": "#242424", "edge": "#454545",
             "line": "#454545", "accent": "#e34234", "done": "#6fae5a", "now": "#33211b"},
}

ITEM = re.compile(r"- ([☑◐☐]) \*\*(.+?)\*\*: (.+)")


def sections(text):
    """[(title, [(state, name, note)])] of the sections that have items."""
    found = []
    for line in text.splitlines():
        if line.startswith("## "):
            found.append((line[3:], []))
        elif found and (item := ITEM.fullmatch(line)):
            state, name, note = item.groups()
            note = re.sub(r"\[(.+?)\]\(.+?\)", r"\1", note)
            for part, value in (("name", name), ("note", note)):
                if len(value) > MOST[part]:
                    sys.exit(f"draw_roadmap: too long for its box: {value}")
            found[-1][1].append((state, name, note))
    return [one for one in found if one[1]]


def mark(state, y, look):
    """The sign of an item on the line."""
    if state == "☑":
        return (f'<circle cx="{LINE}" cy="{y}" r="8" fill="{look["done"]}"/>'
                f'<path d="M{LINE - 4} {y}l3 3.2 5-6" fill="none" stroke="{look["box"]}" '
                'stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>')
    ring = (f'<circle cx="{LINE}" cy="{y}" r="7" fill="{look["box"]}" '
            f'stroke="{look["accent" if state == "◐" else "muted"]}" stroke-width="2"/>')
    if state == "◐":
        ring += f'<path d="M{LINE} {y - 7}a7 7 0 0 0 0 14z" fill="{look["accent"]}"/>'
    return ring


def drawn(parts, look):
    """The picture as SVG."""
    out = []
    y = 8
    for number, (title, items) in enumerate(parts):
        accent = look["accent"] if number == 0 else look["muted"]
        out.append(f'<circle cx="{LINE}" cy="{y + 22}" r="5" fill="{accent}"/>')
        out.append(f'<text x="{LEFT}" y="{y + 29}" font-size="21" font-weight="700" '
                   f'fill="{accent}">{escape(title)}</text>')
        y += HEAD - 12
        for state, name, note in items:
            fill = look["now"] if state == "◐" else look["box"]
            edge = look["accent"] if state == "◐" else look["edge"]
            out.append(f'<rect x="{LEFT}" y="{y}" width="{WIDTH - LEFT - 8}" height="{BOX}" rx="8" '
                       f'fill="{fill}" stroke="{edge}"/>')
            out.append(mark(state, y + BOX // 2, look))
            out.append(f'<text x="{LEFT + 16}" y="{y + 21}" font-size="15" font-weight="600" '
                       f'fill="{look["text"]}">{escape(name)}</text>')
            out.append(f'<text x="{LEFT + 16}" y="{y + 39}" font-size="13" '
                       f'fill="{look["muted"]}">{escape(note)}</text>')
            y += BOX + GAP
        y += 12
    line = (f'<path d="M{LINE} 30V{y - 12 - GAP - BOX // 2}" stroke="{look["line"]}" '
            'stroke-width="3"/>')
    return (
        "<!-- SPDX-License-Identifier: GPL-3.0-or-later -->\n"
        "<!-- Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk) -->\n"
        "<!-- Drawn by tools/draw_roadmap.py from docs/roadmap.md: change the list, not this. -->\n"
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{y}" '
        f'viewBox="0 0 {WIDTH} {y}" font-family="system-ui, -apple-system, \'Segoe UI\', Ubuntu, '
        'Cantarell, \'Noto Sans\', sans-serif">\n' + "\n".join([line, *out]) + "\n</svg>\n")


def main():
    """Writes the pictures, or checks them."""
    check = sys.argv[1:] == ["--check"]
    if sys.argv[1:] and not check:
        sys.exit("Usage: draw_roadmap.py [--check]")
    parts = sections((DOCS / "roadmap.md").read_text(encoding="utf-8"))
    if not parts:
        sys.exit("draw_roadmap: docs/roadmap.md has no items")
    for name, look in LOOKS.items():
        picture = DOCS / "about" / "images" / f"roadmap-{name}.svg"
        svg = drawn(parts, look)
        if not check:
            picture.parent.mkdir(exist_ok=True)
            picture.write_text(svg, encoding="utf-8")
        elif not picture.is_file() or picture.read_text(encoding="utf-8") != svg:
            sys.exit(f"draw_roadmap: {picture.name} is old: run tools/draw_roadmap.py")


if __name__ == "__main__":
    main()
