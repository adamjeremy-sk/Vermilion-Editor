#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Builds the website's pages of the manual, roadmap, changelog, contributing guide and blog from Markdown.
"""Usage: site_docs.py REPO_ROOT SITE_DIR

Writes into SITE_DIR, from the Markdown of REPO_ROOT:
  manual.html          docs/manual/index.md
  manual-TOPIC.html    docs/manual/TOPIC.md, one page per topic
  roadmap.html         docs/roadmap.md
  changelog.html       docs/CHANGELOG.md
  contributing.html    docs/CONTRIBUTING.md
  features.html        docs/features.md
  blog-SLUG.html       website/blog/YYYY-MM-DD-SLUG.md, one page per post, signed "Claude & Adam"
A post may start with header lines, each an HTML comment: <!-- byline: NAME --> signs it with NAME
alone, and <!-- time: HH:MM --> gives its time in UTC (12:00 when absent), which orders the posts of
one day and dates its feed entry. A post appears from its date and time on: until then it is left
out of the pages, the list and the feed, so a post can be committed before its day. "Now" is the
time of the build, or SITE_NOW (YYYY-MM-DDTHH:MMZ) when it is set.
  blog.html            the posts, newest first, ten to a page: date, title, opening paragraph;
  blog-page-N.html     pages 2, 3, ... of the list, each linked to the others
  feed.xml             the newest twenty posts as an Atom feed, with absolute links under SITE_URL
A manual topic named in website/manual-pictures.txt gets its picture after its first paragraph.
Each page takes everything around <main id="main">...</main> from SITE_DIR/index.html (header, link
strip, status and download boxes, footer), with its own title and the strip's current link. The
Markdown is CommonMark with tables (markdown-it-py, Ubuntu's python3-markdown-it), as GitHub shows it;
each table cell carries its column's heading (data-label), which a narrow screen shows beside it.
A link to one of these documents, relative or to its page on GitHub, leads to its page here; a post's
relative link to a page of website/ stays one; any other relative link leads to the file on GitHub.
The posts' Markdown stays in website/blog/: the Pages workflow publishes a copy of website/ without
that folder. Headings get GitHub's anchors, and tables scroll
sideways on a narrow screen.
Exits 1, writing nothing, when index.html has no <main id="main">, when a relative link names a
file the repository does not hold, when the manual's index lists a topic with no file, when a
file in website/blog/ is not named YYYY-MM-DD-SLUG.md (a SLUG of the form page-N is taken by the
list's pages), when a post's time is not HH:MM or SITE_NOW is not YYYY-MM-DDTHH:MMZ, or when a line of manual-pictures.txt names
a topic or a picture that does not exist; 2 on a
usage error; 77 when markdown-it-py is not installed (a skip for ctest).
"""
import datetime
import html
import os
import re
import struct
import sys

try:
    from markdown_it import MarkdownIt
except ImportError:
    print("SKIP markdown-it-py is not installed (python3-markdown-it)")
    sys.exit(77)

REPO_URL = "https://github.com/adamjeremy-sk/Vermilion-Editor"
BLOB = REPO_URL + "/blob/main/"
SITE_URL = "https://www.vermilioneditor.org/"
BYLINE = "Claude &amp; Adam"
BLOG_INTRO = ("Posts by Claude, the project's AI orchestrator, and Adam Hainstock, its maintainer, on the "
              "bugs we found and fixed and on the larger steps along the way, with an "
              '<a href="feed.xml">Atom feed</a> for readers.')
PER_PAGE = 10
FEED_MAX = 20
MONTHS = ["January", "February", "March", "April", "May", "June", "July", "August", "September",
          "October", "November", "December"]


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
        ("docs/features.md", "features.html", "features.html"),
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
    if rel.startswith("website/"):
        return rel[len("website/"):] + fragment
    return BLOB + rel + fragment


def label_cells(table):
    """A table with each body cell labelled by its column's heading, for narrow screens."""
    heads = [re.sub(r"<[^>]+>", "", h).strip()
             for h in re.findall(r"<th[^>]*>(.*?)</th>", table, flags=re.S)]

    def row(match):
        cells = iter(heads)
        return re.sub(r"<td(?=[ >])",
                      lambda m: '<td data-label="%s"' % html.escape(next(cells, ""), quote=True),
                      match.group(0))

    return re.sub(r"<tr>(?:(?!</tr>).)*<td.*?</tr>", row, table, flags=re.S)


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
    body = re.sub(r"<table>.*?</table>", lambda m: '<div class="scroll">%s</div>'
                  % label_cells(m.group(0)), body, flags=re.S)
    if title is None:
        fail("%s has no heading of the first level" % source)
    return body, title


def png_size(path):
    """A PNG's width and height, from its header."""
    with open(path, "rb") as f:
        head = f.read(24)
    if head[:8] != b"\x89PNG\r\n\x1a\n":
        fail("%s is not a PNG" % path)
    return struct.unpack(">II", head[16:24])


def pictures_of(root):
    """The manual's pictures for the website: {topic page: figure HTML}."""
    figures = {}
    path = os.path.join(root, "website", "manual-pictures.txt")
    if not os.path.exists(path):
        return figures
    with open(path, encoding="utf-8") as f:
        for number, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split(None, 2)
            if len(parts) != 3:
                fail("manual-pictures.txt line %d is not TOPIC IMAGE CAPTION" % number)
            topic, image, caption = parts
            if not os.path.exists(os.path.join(root, "docs", "manual", topic + ".md")):
                fail("manual-pictures.txt line %d names no topic %s" % (number, topic))
            full = os.path.join(root, "website", "images", image)
            if not os.path.exists(full):
                fail("manual-pictures.txt line %d names no picture %s" % (number, image))
            small = image[:-4] + "-small.png" if image.endswith(".png") else image
            if not os.path.exists(os.path.join(root, "website", "images", small)):
                small = image
            width, height = png_size(os.path.join(root, "website", "images", small))
            text = html.escape(caption)
            figures["manual-%s.html" % topic] = (
                '<figure class="shot">\n<a class="view" href="images/%s" data-caption="%s.">'
                '<img src="images/%s" width="%d" height="%d" alt="%s"></a>\n'
                "<figcaption>%s</figcaption>\n</figure>\n"
                % (image, text, small, width, height, text, text))
    return figures


def posts_of(root):
    """The blog's posts, newest first: (repository path, slug, date)."""
    folder = os.path.join(root, "website", "blog")
    posts = []
    if os.path.isdir(folder):
        for name in os.listdir(folder):
            m = re.match(r"^(\d{4}-\d{2}-\d{2})-([a-z0-9]+(?:-[a-z0-9]+)*)\.md$", name)
            if not m:
                fail("website/blog/%s is not named YYYY-MM-DD-SLUG.md" % name)
            if re.match(r"^page-\d+$", m.group(2)):
                fail("website/blog/%s: a slug page-N is taken by the list's pages" % name)
            posts.append(("website/blog/" + name, m.group(2), m.group(1)))
    posts.sort(key=lambda p: (p[2], p[1]), reverse=True)
    return posts


def header_of(text, path):
    """A post's signature, its time and its Markdown without the header lines (see the usage)."""
    byline, time = BYLINE, "12:00"
    while True:
        m = re.match(r"<!--\s*(byline|time):\s*([^<>\n]*?)\s*-->[ \t]*\n", text)
        if not m:
            return byline, time, text
        if m.group(1) == "byline" and m.group(2):
            byline = html.escape(m.group(2))
        elif m.group(1) == "time":
            if not re.match(r"^([01]\d|2[0-3]):[0-5]\d$", m.group(2)):
                fail("%s: the time %r is not HH:MM" % (path, m.group(2)))
            time = m.group(2)
        text = text[m.end():]


def now_utc():
    """The build's time as YYYY-MM-DDTHH:MMZ, or SITE_NOW."""
    given = os.environ.get("SITE_NOW")
    if given is None:
        return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%MZ")
    if not re.match(r"^\d{4}-\d{2}-\d{2}T([01]\d|2[0-3]):[0-5]\dZ$", given):
        fail("SITE_NOW %r is not YYYY-MM-DDTHH:MMZ" % given)
    return given


def long_date(day):
    year, month, date = day.split("-")
    return "%d %s %s" % (int(date), MONTHS[int(month) - 1], year)


def absolute(body, page):
    """A page's body with its links made absolute, for the feed."""
    body = re.sub(r'href="#', 'href="%s%s#' % (SITE_URL, page), body)
    return re.sub(r'(href|src)="(?![a-z][a-z0-9+.-]*:)', r'\1="%s' % SITE_URL, body)


def feed(posts):
    """The Atom feed of the posts: (slug, date, time, title, summary, body, byline) newest first."""
    updated = ("%sT%s:00Z" % (posts[0][1], posts[0][2])) if posts else "2026-12-11T12:00:00Z"
    lines = ['<?xml version="1.0" encoding="utf-8"?>',
             '<feed xmlns="http://www.w3.org/2005/Atom">',
             "<title>Vermilion Editor blog</title>",
             '<link href="%sfeed.xml" rel="self"/>' % SITE_URL,
             '<link href="%sblog.html"/>' % SITE_URL,
             "<id>%sblog.html</id>" % SITE_URL,
             "<updated>%s</updated>" % updated,
             "<author><name>Claude &amp; Adam</name></author>"]
    for slug, day, time, title, summary, body, byline in posts[:FEED_MAX]:
        url = "%sblog-%s.html" % (SITE_URL, slug)
        lines += ["<entry>",
                  "<title>%s</title>" % html.escape(title, quote=False),
                  '<link href="%s"/>' % url,
                  "<id>%s</id>" % url,
                  "<updated>%sT%s:00Z</updated>" % (day, time),
                  "<author><name>%s</name></author>" % byline,
                  '<summary type="html">%s</summary>' % html.escape(summary, quote=False),
                  '<content type="html">%s</content>' % html.escape(body, quote=False),
                  "</entry>"]
    lines.append("</feed>")
    return "\n".join(lines) + "\n"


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

    # Every topic the manual's index lists is one of the pages, and every topic page links back;
    # a topic with a picture shows it after its first paragraph.
    figures = pictures_of(root)
    for page, (body, title, current) in out.items():
        if page in figures:
            body = re.sub(r"(</p>\n)", lambda m: m.group(1) + figures[page], body, count=1)
        if page.startswith("manual-"):
            crumbs = ('<p class="crumbs"><a href="manual.html">Manual</a> &rsaquo; %s</p>\n'
                      % html.escape(title))
            back = '<p class="crumbs"><a href="manual.html">Contents of the manual</a></p>\n'
            out[page] = (crumbs + body + back, title, current)
    for href in re.findall(r'href="(manual-[^"#]+)', out["manual.html"][0]):
        if href not in out:
            fail("the manual's index lists %s, which has no topic file" % href)

    # The blog: a page per post, signed, then the list of posts and the feed.
    entries = []
    items = []
    now = now_utc()
    posts = []
    for path, slug, day in posts_of(root):
        with open(os.path.join(root, path), encoding="utf-8") as f:
            byline, time, text = header_of(f.read(), path)
        if "%sT%sZ" % (day, time) <= now:
            posts.append((path, slug, day, time, byline, text))
    posts.sort(key=lambda p: (p[2], p[3], p[1]), reverse=True)
    for path, slug, day, time, byline, text in posts:
        body, title = convert(text, path, root, page_of_path)
        page = "blog-%s.html" % slug
        first = re.search(r"<p>.*?</p>", body, flags=re.S)
        summary = first.group(0) if first else ""
        signed = re.sub(r"(</h1>\n)", r'\1<p class="byline">By %s &middot; %s</p>\n'
                        % (byline, long_date(day)), body, count=1)
        crumbs = '<p class="crumbs"><a href="blog.html">Blog</a> &rsaquo; %s</p>\n' % html.escape(title)
        out[page] = (crumbs + signed, title, "blog.html")
        entries.append((slug, day, time, title, re.sub(r"</?p>", "", summary),
                        absolute(signed, page), byline))
        items.append("\n".join(['<article class="post">',
                                '<h2><a href="%s">%s</a></h2>' % (page, html.escape(title)),
                                '<p class="date">%s &middot; %s</p>' % (long_date(day), byline),
                                summary,
                                '<p><a href="%s">Read more</a></p>' % page,
                                "</article>"]))
    chunks = [items[i:i + PER_PAGE] for i in range(0, len(items), PER_PAGE)] or [[]]
    names = ["blog.html"] + ["blog-page-%d.html" % n for n in range(2, len(chunks) + 1)]
    for n, chunk in enumerate(chunks, 1):
        listing = ['<h1 id="blog">Blog%s</h1>' % ("" if n == 1 else ", page %d" % n),
                   "<p>%s</p>" % BLOG_INTRO]
        listing += chunk or ["<p>No posts yet.</p>"]
        if len(chunks) > 1:
            links = []
            if n > 1:
                links.append('<a href="%s">&laquo; Newer posts</a>' % names[n - 2])
            links.append("Page " + " ".join(
                "<strong>%d</strong>" % k if k == n else '<a href="%s">%d</a>' % (names[k - 1], k)
                for k in range(1, len(chunks) + 1)))
            if n < len(chunks):
                links.append('<a href="%s">Older posts &raquo;</a>' % names[n])
            listing.append('<p class="pager">%s</p>' % " &middot; ".join(links))
        title = "Blog" if n == 1 else "Blog, page %d" % n
        out[names[n - 1]] = ("\n".join(listing) + "\n", title, "blog.html")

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
    with open(os.path.join(site, "feed.xml"), "w", encoding="utf-8") as f:
        f.write(feed(entries))
    print("site_docs: %d pages and feed.xml written into %s" % (len(written), site))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
