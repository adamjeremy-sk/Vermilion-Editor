#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Builds the website's pages of the manual, roadmap, changelog and contributing guide from Markdown.
"""Usage: site_docs.py REPO_ROOT SITE_DIR

Writes into SITE_DIR, from the Markdown of REPO_ROOT:
  manual.html          docs/manual/index.md
  manual-TOPIC.html    docs/manual/TOPIC.md, one page per topic
  roadmap.html         docs/roadmap.md
  changelog.html       docs/CHANGELOG.md
  contributing.html    docs/CONTRIBUTING.md
Each page takes everything around <main id="main">...</main> from SITE_DIR/index.html (header, link
strip, status and download boxes, footer), with its own title and the strip's current link. The
Markdown is CommonMark with tables (markdown-it-py, Ubuntu's python3-markdown-it), as GitHub shows it.
A link to one of these documents, relative or to its page on GitHub, leads to its page here; any
other relative link leads to the file on GitHub. Headings get GitHub's anchors, and tables scroll
sideways on a narrow screen.
Exits 1, writing nothing, when index.html has no <main id="main">, when a relative link names a
file the repository does not hold, or when the manual's index lists a topic with no file; 2 on a
usage error; 77 when markdown-it-py is not installed (a skip for ctest).
"""
import html
import os
import re
import sys

try:
    from markdown_it import MarkdownIt
except ImportError:
    print("SKIP markdown-it-py is not installed (python3-markdown-it)")
    sys.exit(77)

REPO_URL = "https://github.com/adamjeremy-sk/Vermilion-Editor"
BLOB = REPO_URL + "/blob/main/"


def fail(message):
    print("site_docs: " + message, file=sys.stderr)
    sys.exit(1)


def pages_of(root):
    """The documents to convert: (repository path, page name, the strip's link that is current)."""
    pages = [
        ("docs/manual/index.md", "manual.html", "manual.html"),
        ("docs/roadmap.md", "roadmap.html", "roadmap.html"),
        ("docs/CHANGELOG.md", "changelog.html", "changelog.html"),
        ("docs/CONTRIBUTING.md", "contributing.html", "contributing.html"),
    ]
    manual = os.path.join(root, "docs", "manual")
    for name in sorted(os.listdir(manual)):
        if name.endswith(".md") and name != "index.md":
            pages.append(("docs/manual/" + name, "manual-" + name[:-3] + ".html", "manual.html"))
    return pages


def slug(text, seen):
    """GitHub's anchor for a heading: lower case, punctuation dropped, spaces as hyphens, numbered
    when repeated."""
    base = re.sub(r"[^\w\- ]", "", text.strip().lower()).replace(" ", "-")
    anchor = base
    n = seen.get(base, 0)
    if n:
        anchor = "%s-%d" % (base, n)
    seen[base] = n + 1
    return anchor


def target_of(href, source, root, page_of_path):
    """Where a link of the document at repository path SOURCE leads on the site."""
    path, _, fragment = href.partition("#")
    fragment = "#" + fragment if fragment else ""
    if path.startswith(BLOB):
        rel = path[len(BLOB):]
        return page_of_path.get(rel, path) + fragment if rel in page_of_path else href
    if re.match(r"^[a-z][a-z0-9+.-]*:", path) or path.startswith("/"):
        return href
    if not path:
        return href
    rel = os.path.normpath(os.path.join(os.path.dirname(source), path)).replace(os.sep, "/")
    if rel.startswith("../") or not os.path.exists(os.path.join(root, rel)):
        fail("%s links to %s, which the repository does not hold" % (source, path))
    if rel in page_of_path:
        return page_of_path[rel] + fragment
    return BLOB + rel + fragment


def convert(text, source, root, page_of_path):
    """The page's body and its first heading."""
    text = re.sub(r"<!--.*?-->\s*", "", text, flags=re.S)
    md = MarkdownIt("commonmark", {"html": False}).enable("table").enable("strikethrough")
    tokens = md.parse(text)
    seen = {}
    title = None
    for i, token in enumerate(tokens):
        if token.type == "heading_open":
            words = tokens[i + 1].content
            token.attrSet("id", slug(words, seen))
            if token.tag == "h1" and title is None:
                title = words
        if token.type == "inline" and token.children:
            for child in token.children:
                if child.type == "link_open":
                    child.attrSet("href", target_of(child.attrGet("href"), source, root,
                                                    page_of_path))
    body = md.renderer.render(tokens, md.options, {})
    body = body.replace("<table>", '<div class="scroll"><table>').replace("</table>",
                                                                        "</table></div>")
    if title is None:
        fail("%s has no heading of the first level" % source)
    return body, title


def main(argv):
    if len(argv) != 3:
        print("usage: site_docs.py REPO_ROOT SITE_DIR", file=sys.stderr)
        return 2
    root, site = argv[1], argv[2]
    try:
        with open(os.path.join(site, "index.html"), encoding="utf-8") as f:
            index = f.read()
    except OSError as e:
        fail("cannot read %s/index.html: %s" % (site, e))
    start = index.find('<main id="main">')
    end = index.find("</main>")
    if start < 0 or end < start:
        fail("index.html has no <main id=\"main\"> ... </main>")
    before = index[:start + len('<main id="main">')]
    after = index[end:]
    before = before.replace(' aria-current="page"', "")

    pages = pages_of(root)
    page_of_path = {path: page for path, page, _ in pages}
    topic_title = {}
    out = {}
    for path, page, current in pages:
        with open(os.path.join(root, path), encoding="utf-8") as f:
            body, title = convert(f.read(), path, root, page_of_path)
        topic_title[page] = title
        out[page] = (body, title, current)

    # Every topic the manual's index lists is one of the pages, and every topic page links back.
    for page, (body, title, current) in out.items():
        if page.startswith("manual-"):
            crumbs = ('<p class="crumbs"><a href="manual.html">Manual</a> &rsaquo; %s</p>\n'
                      % html.escape(title))
            back = '<p class="crumbs"><a href="manual.html">Contents of the manual</a></p>\n'
            out[page] = (crumbs + body + back, title, current)
    for href in re.findall(r'href="(manual-[^"#]+)', out["manual.html"][0]):
        if href not in out:
            fail("the manual's index lists %s, which has no topic file" % href)

    written = []
    for page, (body, title, current) in out.items():
        head = re.sub(r"<title>.*?</title>",
                      "<title>%s - Vermilion Editor</title>" % html.escape(title), before,
                      count=1, flags=re.S)
        head = head.replace('<a href="%s">' % current,
                            '<a href="%s" aria-current="page">' % current, 1)
        with open(os.path.join(site, page), "w", encoding="utf-8") as f:
            f.write(head + "\n" + body + after)
        written.append(page)
    print("site_docs: %d pages written into %s" % (len(written), site))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
