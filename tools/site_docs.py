#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# Builds the website's pages of the manual, changelog, contributing guide and blog
# from Markdown.
"""Usage: site_docs.py REPO_ROOT SITE_DIR

Writes into SITE_DIR, from the Markdown of REPO_ROOT:
  manual/index.html    docs/manual/index.md (linked as manual/)
  manual/TOPIC.html    docs/manual/TOPIC.md, one page per topic
  changelog.html       docs/CHANGELOG.md, four releases to a page, with a line between two
  contributing.html    docs/CONTRIBUTING.md
  blog/SLUG.html       website/blog/YYYY-MM-DD-SLUG.md, one page per post, signed "Claude & Adam"
A post may start with header lines, each an HTML comment: <!-- byline: NAME --> signs it with NAME
alone, <!-- teaser: TEXT --> is the line under its title on the front page (its date when absent),
<!-- time: HH:MM --> gives its time (00:00 when absent), which orders the posts of one day and
dates its feed entry, and <!-- comments: off --> leaves out the comments. A post's date and time are UTC-6, the maintainer's time zone, which
has no summer time; the feed and the sitemap give them in UTC. A post appears from its date and time
on, so a post dated a day appears at that day's first Pages run (02:07 UTC-6): until then it is left
out of the pages, the list and the feed, so a post can be committed before its day. "Now" is the
time of the build, or SITE_NOW (YYYY-MM-DDTHH:MMZ, in UTC) when it is set.
  blog/index.html      the posts, newest first, seven to a page: date, title, opening paragraph
                       (linked as blog/);
  blog/page-N.html     pages 2, 3, ... of the list, each linked to the others
  index.html           the front page as it is, with the newest three posts and the newest three
                       releases, each between its two marks
  feed.xml             the newest twenty posts as an Atom feed, with absolute links under SITE_URL;
                       its id and its entries' ids keep the addresses of before the move (blog.html,
                       blog-SLUG.html), so that readers do not see the posts as new
  news.html            the releases of SITE_DIR's own hand-written news page, seven to a page, each
                       with its first paragraph and a link to its own page;
  news-page-N.html     pages 2, 3, ... of it, each linked to the others
  news/vVERSION.html   a page per release, with its whole text. An <article> may hold the lines
                       <!-- teaser: TEXT -->, which the front page shows (its first paragraph when
                       absent), and <!-- comments: off -->
  sitemap.xml          every page of SITE_DIR for search engines, each with the time in UTC of the
                       last commit that changed its source (none outside a git checkout), a post's
                       no earlier than its date and time; website/robots.txt names it
  manual.html, manual-TOPIC.html, blog.html, blog-page-N.html and blog-SLUG.html
                       forwarding pages at the addresses of before the move (2026-12-12), each
                       sending the reader to the page's new address with its #anchor; they are
                       kept out of the sitemap and of search engines
  roadmap.html         a forwarding page too, to docs/roadmap.md on GitHub: the website has had no
                       roadmap of its own since the end of 2026
  guides/...           forwarding pages too: the Linux guides moved to the maintainer's own website
                       on 2026-12-24, and these pages let search engines follow the move
A manual topic named in website/manual-pictures.txt gets its picture after its first paragraph.
Each post and each release ends with the comments, unless its line "comments: off" says otherwise: a
bar that site.js opens, and then a discussion in the category Comments of the project's GitHub
Discussions, shown by giscus (https://giscus.app). The discussion is named after the page without its
.html, as blog/SLUG or news/vVERSION, so a page that changes its address loses its comments.
Each page takes from SITE_DIR/index.html everything before <main id="main"> (the header with its
links), the box that starts with <section class="box get"> (Download), beside which it puts boxes of
its own, and everything from <footer> on, with its own title and the strip's current link; in a
page of a folder, the frame's relative links and pictures are given from that folder. Its head
also gets its own description (its first paragraph outside a quote, cut at a word to 160
characters), its canonical address and the Open Graph lines a shared link shows. The
Markdown is CommonMark with tables (markdown-it-py, Ubuntu's python3-markdown-it), as GitHub shows it;
each table cell carries its column's heading (data-label), which a narrow screen shows beside it.
A link to one of these documents, relative or to its page on GitHub, leads to its page here; a post's
relative link to a page of website/ stays one; any other relative link leads to the file on GitHub.
Every link between the site's pages is relative to the page it is on.
The posts' Markdown stays in website/blog/, and the translations in website/translations/: the
Pages workflow publishes a copy of website/ without those folders.
site_languages.py, beside this file, adds the menu of languages and the translated pages LANGUAGE/
once website/translations/ holds any; SITE_ENGLISH_ONLY=1 leaves them out. Headings get GitHub's anchors, and tables scroll
sideways on a narrow screen.
Exits 1, writing nothing, when index.html has no <main id="main">, no Download box, no <footer> or no marks for the newest posts and news, when news.html has no
<div class="news-full"> of articles closed just before </main>, or an article without its id, heading, date or text, when a relative link names a
file the repository does not hold, when the manual's index lists a topic with no file, when a
file in website/blog/ is not named YYYY-MM-DD-SLUG.md (a SLUG of the form page-N is taken by the
list's pages), when a post's time is not HH:MM or SITE_NOW is not YYYY-MM-DDTHH:MMZ, or when a line of manual-pictures.txt names
a topic or a picture that does not exist; 2 on a
usage error; 77 when markdown-it-py is not installed (a skip for ctest).
"""
import datetime
import html
import os
import posixpath
import re
import struct
import subprocess
import sys
import urllib.parse

try:
    from markdown_it import MarkdownIt
except ImportError:
    print("SKIP markdown-it-py is not installed (python3-markdown-it)")
    sys.exit(77)

import site_languages

REPO_URL = "https://github.com/adamjeremy-sk/Vermilion-Editor"
BLOB = REPO_URL + "/blob/main/"
SITE_URL = "https://www.vermilioneditor.org/"
BYLINE = "Claude &amp; Adam"
BLOG_INTRO = ("Posts by Claude, the project's AI orchestrator, and Adam Hainstock, its maintainer, on the "
              "bugs we found and fixed and on the larger steps along the way, with an "
              '<a href="../feed.xml">Atom feed</a> for readers.')
# Where the Linux guides live since 2026-12-24, and the addresses that they had here.
GUIDES_URL = "https://adamjeremy-sk.ca/guides/"
GUIDES_MOVED = {
    "permissions": ["mode-bits", "octal-notation", "symbolic-notation"],
    "races": ["concurrency-in-code", "databases-and-distributed-systems", "history-and-incidents",
              "security"],
    "symlinks": ["fundamentals", "history", "security"],
}
PER_PAGE = 7
CHANGES_PER_PAGE = 4
# Where the comments are, for a visitor without the script that shows them.
TALK_URL = REPO_URL + "/discussions/categories/comments"
# Who has no account at GitHub can write here.
WRITE_URL = "https://www.adamjeremy-sk.ca"
# The documents that a hand-written page of the website stands for.
HAND_WRITTEN = {"docs/features.md": "features.html"}
FEED_MAX = 20
# A page's description for search results is cut at a word to this many characters; the picture
# that a shared link shows is the main window.
DESCRIPTION_MAX = 160
SHARE_IMAGE = SITE_URL + "images/main-window.png"
POST_ZONE = datetime.timezone(datetime.timedelta(hours=-6), "UTC-6")
MONTHS = ["January", "February", "March", "April", "May", "June", "July", "August", "September",
          "October", "November", "December"]


def link(target, here):
    """The relative address of the page TARGET, a path from the site's root (a folder's index.html
    as the folder, "manual/"), seen from the page HERE."""
    if target.endswith("/index.html"):
        target = target[:-len("index.html")]
    rel = posixpath.relpath(target, posixpath.dirname(here) or ".")
    if target.endswith("/"):
        rel = "./" if rel == "." else rel + "/"
    return rel


def up_from(here):
    """What leads from the page HERE back to the site's root: "" or "../" once per folder."""
    return "../" * here.count("/")


def framed(text, here):
    """The frame taken from index.html, its relative links and pictures given from HERE's folder."""
    up = up_from(here)
    if not up:
        return text
    return re.sub(r'\b(href|src)="(?![a-z][a-z0-9+.-]*:|/|#)([^"]*)"',
                  lambda m: '%s="%s%s"' % (m.group(1), up, m.group(2)), text)


def description_of(body):
    """The description of a page whose body is BODY: its first paragraph outside a quote of at
    least 60 characters (a date line is passed over), as plain text, cut to DESCRIPTION_MAX
    characters at the end of a sentence or else at a word; None when it has no paragraph."""
    text = re.sub(r"<blockquote>.*?</blockquote>", "", body, flags=re.S)
    plains = [" ".join(html.unescape(re.sub(r"<[^>]+>", "", p)).split())
              for p in re.findall(r"<p>(.*?)</p>", text, flags=re.S)]
    if not plains:
        return None
    plain = next((p for p in plains if len(p) >= 60), plains[0])
    if plain.endswith(":"):
        plain = plain[:-1] + "."
    if len(plain) > DESCRIPTION_MAX:
        cut = plain[:DESCRIPTION_MAX]
        end = max(cut.rfind(". "), cut.rfind("? "), cut.rfind("! "))
        if end >= 60:
            plain = cut[:end + 1]
        else:
            plain = cut[:DESCRIPTION_MAX - 1].rsplit(" ", 1)[0].rstrip(",;:") + "\u2026"
    return plain


def attribute(text):
    """TEXT made safe inside an HTML attribute in double quotes."""
    return html.escape(text, quote=False).replace('"', "&quot;")


def page_head(before, page, title, description, kind, talk):
    """The head of the page PAGE from the front page's BEFORE: its own title, description, address
    for search engines (canonical) and the lines a shared link shows (Open Graph), KIND being
    "article" or "website"; with comments (TALK), also the address that its discussion on GitHub
    leads back to."""
    head = re.sub(r"<title>.*?</title>",
                  "<title>%s - Vermilion Editor</title>" % html.escape(title), before,
                  count=1, flags=re.S)
    head = re.sub(r'\n<link rel="canonical"[^>]*>|\n<meta property="og:[^>]*>', "", head)
    if description:
        head = re.sub(r'(<meta name="description" content=")[^"]*(">)',
                      lambda m: m.group(1) + attribute(description) + m.group(2), head, count=1)
    shown = re.search(r'<meta name="description" content="([^"]*)">', head).group(1)
    url = SITE_URL + link(page, "index.html")
    lines = ['<link rel="canonical" href="%s">' % url,
             '<meta property="og:type" content="%s">' % kind,
             '<meta property="og:site_name" content="Vermilion Editor">',
             '<meta property="og:title" content="%s">' % attribute(title),
             '<meta property="og:description" content="%s">' % shown,
             '<meta property="og:url" content="%s">' % url,
             '<meta property="og:image" content="%s">' % SHARE_IMAGE]
    if talk:
        lines.append('<meta name="giscus:backlink" content="%s">' % url)
    return re.sub(r'(<meta name="description" content="[^"]*">)',
                  lambda m: m.group(1) + "\n" + "\n".join(lines), head, count=1)


def forward(new):
    """A forwarding page to NEW, a path from the site's root or an address of another website,
    keeping the #anchor."""
    away = "://" in new
    to = new if away else link(new, "index.html")
    full = to if away else SITE_URL + to
    return "\n".join([
        "<!DOCTYPE html>",
        '<html lang="en">',
        "<head>",
        '<meta charset="utf-8">',
        "<title>Moved - Vermilion Editor</title>",
        *([] if away else ['<meta name="robots" content="noindex">']),
        '<link rel="canonical" href="%s">' % full,
        "<script>location.replace(%s + location.hash);</script>" % ('"%s"' % to),
        '<meta http-equiv="refresh" content="0; url=%s">' % to,
        "</head>",
        "<body>",
        '<p>This page has moved to <a href="%s">%s</a>.</p>' % (to, full),
        "</body>",
        "</html>",
        ""])


def fail(message):
    print("site_docs: " + message, file=sys.stderr)
    sys.exit(1)


def pages_of(root):
    """The documents to convert: (repository path, page name, the strip's link that is current)."""
    pages = [
        ("docs/manual/index.md", "manual/index.html", "manual/"),
        ("docs/CHANGELOG.md", "changelog.html", "news.html"),
        ("docs/CONTRIBUTING.md", "contributing.html", "contributing.html"),
    ]
    manual = os.path.join(root, "docs", "manual")
    for name in sorted(os.listdir(manual)):
        if name.endswith(".md") and name != "index.md":
            pages.append(("docs/manual/" + name, "manual/" + name[:-3] + ".html", "manual/"))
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


def target_of(href, source, root, page_of_path, here):
    """Where a link of the document at repository path SOURCE, shown as the page HERE, leads."""
    path, _, fragment = href.partition("#")
    fragment = "#" + fragment if fragment else ""
    if path.startswith(BLOB):
        rel = path[len(BLOB):]
        return link(page_of_path[rel], here) + fragment if rel in page_of_path else href
    if re.match(r"^[a-z][a-z0-9+.-]*:", path) or path.startswith("/"):
        return href
    if not path:
        return href
    rel = os.path.normpath(os.path.join(os.path.dirname(source), path)).replace(os.sep, "/")
    if rel.startswith("../") or not os.path.exists(os.path.join(root, rel)):
        fail("%s links to %s, which the repository does not hold" % (source, path))
    if rel in page_of_path:
        return link(page_of_path[rel], here) + fragment
    if rel.startswith("website/"):
        return link(rel[len("website/"):], here) + fragment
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


def convert(text, source, root, page_of_path, here):
    """The body of the page HERE and its first heading."""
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
                                                    page_of_path, here))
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
            text = html.escape(caption.strip(), quote=True)
            # A picture taken in every look has three twins beside it, NAME-dark.png, NAME-gtk.png and
            # NAME-gtk-dark.png, and the -small.png of each when it has thumbnails; the page shows
            # the one of its own look (style.css). A picture without all of them shows in each look.
            twins = [("in-dark", "data-dark", "-dark"), ("in-gtk", "data-gtk", "-gtk"),
                     ("in-gtk-dark", "data-gtk-dark", "-gtk-dark")]
            end = "" if small == image else "-small"
            every = all(os.path.exists(os.path.join(root, "website", "images",
                                                    image[:-4] + look + part + ".png"))
                        for _, _, look in twins for part in {"", end})
            shown = [("in-light", small)]
            data = ""
            if every:
                shown += [(name, image[:-4] + look + end + ".png") for name, _, look in twins]
                data = "".join(' %s="../images/%s%s.png"' % (key, image[:-4], look)
                               for _, key, look in twins)
            picture = ""
            for name, file in shown:
                width, height = png_size(os.path.join(root, "website", "images", file))
                picture += '<img%s src="../images/%s" width="%d" height="%d"%s alt="%s">' % (
                    ' class="%s"' % name if every else "", file, width, height,
                    ' loading="lazy"' if name != "in-light" else "", text)
            figures["manual/%s.html" % topic] = (
                '<figure class="shot">\n<a class="view" href="../images/%s"%s data-caption="%s.">'
                "%s</a>\n<figcaption>%s</figcaption>\n</figure>\n"
                % (image, data, text, picture, text))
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


def switched(word, path):
    """Whether the line <!-- comments: WORD --> of PATH leaves the comments on."""
    if word not in ("on", "off"):
        fail("%s: comments: %s is neither on nor off" % (path, word))
    return word == "on"


def comments(page):
    """The comments at the end of the page PAGE: site.js shows them, and without it a link leads to
    the discussions on GitHub."""
    return "\n".join([
        '<section class="talk" id="comments" data-term="%s" data-themes="%scomments/">'
        % (page[:-len(".html")], up_from(page)),
        '<div class="cm">',
        '<div class="cmtop"><h2>Comments</h2><a class="btn" href="%s">On GitHub</a></div>' % TALK_URL,
        '<div class="in" hidden><div class="giscus"><p>The comments are on their way. If they '
        'don\u2019t come, they\u2019re also <a href="%s">on GitHub</a>.</p></div></div>' % TALK_URL,
        "</div>",
        '<p>No GitHub account? <a href="%s">Write to Adam</a>.</p>' % WRITE_URL,
        "</section>", ""])


def box(title, lines, name=""):
    """A box for the right-hand side, its links given from the site's root."""
    return "\n".join(['<section class="box%s">' % name, "<h2>%s</h2>" % title, '<div class="body">',
                      *lines, "</div>", "</section>", ""])


def linked(target, text):
    """A line of a box that is one link to the page TARGET, its path from the site's root."""
    return '<p><a href="%s">%s</a></p>' % (link(target, "index.html"), text)


def manual_box(index, page):
    """The manual's contents for its page PAGE, from the INDEX's own body: its headings and lists."""
    lines = []
    for m in re.finditer(r"<h2[^>]*>(.*?)</h2>|<ul>|</ul>|<li>(.*?)</li>", index, flags=re.S):
        if m.group(1):
            lines.append("<h3>%s</h3>" % m.group(1))
        elif m.group(2):
            item = m.group(2).replace('<a href="', '<a href="manual/')
            lines.append("<li>%s</li>" % item.replace(
                '<a href="%s">' % page, '<a href="%s" aria-current="page">' % page))
        else:
            lines.append('<ul class="topics">' if m.group(0) == "<ul>" else "</ul>")
    return box("The manual", lines)


def header_of(text, path):
    """A post's signature, its time, its teaser, whether it has comments, and its Markdown without
    the header lines (see the usage)."""
    byline, time, teaser, talk = BYLINE, "00:00", "", True
    while True:
        m = re.match(r"<!--\s*(byline|time|teaser|comments):\s*([^<>\n]*?)\s*-->[ \t]*\n", text)
        if not m:
            return byline, time, teaser, talk, text
        if m.group(1) == "byline" and m.group(2):
            byline = html.escape(m.group(2))
        elif m.group(1) == "teaser":
            teaser = html.escape(m.group(2), quote=False)
        elif m.group(1) == "comments":
            talk = switched(m.group(2), path)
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


def posted_at(day, time):
    """A post's date and time, which are UTC-6, as an aware datetime."""
    return datetime.datetime.strptime("%sT%s" % (day, time), "%Y-%m-%dT%H:%M").replace(
        tzinfo=POST_ZONE)


def feed_time(day, time):
    """A post's date and time in UTC, as the feed writes it."""
    return utc_stamp(posted_at(day, time).timestamp())


def long_date(day):
    year, month, date = day.split("-")
    return "%d %s %s" % (int(date), MONTHS[int(month) - 1], year)


def absolute(body, page):
    """A page's body with its links made absolute, for the feed."""
    base = SITE_URL + page
    return re.sub(r'(href|src)="(?![a-z][a-z0-9+.-]*:)([^"]*)"',
                  lambda m: '%s="%s"' % (m.group(1), urllib.parse.urljoin(base, m.group(2))), body)


def feed(posts):
    """The Atom feed of the posts: (slug, date, time, title, summary, body, byline) newest first."""
    updated = feed_time(posts[0][1], posts[0][2]) if posts else "2026-12-11T12:00:00Z"
    lines = ['<?xml version="1.0" encoding="utf-8"?>',
             '<feed xmlns="http://www.w3.org/2005/Atom">',
             "<title>Vermilion Editor blog</title>",
             '<link href="%sfeed.xml" rel="self"/>' % SITE_URL,
             '<link href="%sblog/"/>' % SITE_URL,
             "<id>%sblog.html</id>" % SITE_URL,
             "<updated>%s</updated>" % updated,
             "<author><name>Claude &amp; Adam</name></author>"]
    for slug, day, time, title, summary, body, byline in posts[:FEED_MAX]:
        url = "%sblog/%s.html" % (SITE_URL, slug)
        lines += ["<entry>",
                  "<title>%s</title>" % html.escape(title, quote=False),
                  '<link href="%s"/>' % url,
                  "<id>%sblog-%s.html</id>" % (SITE_URL, slug),
                  "<updated>%s</updated>" % feed_time(day, time),
                  "<author><name>%s</name></author>" % byline,
                  '<summary type="html">%s</summary>' % html.escape(summary, quote=False),
                  '<content type="html">%s</content>' % html.escape(body, quote=False),
                  "</entry>"]
    lines.append("</feed>")
    return "\n".join(lines) + "\n"


def pager(names, n, newer, older):
    """The links under page N of a list whose pages are NAMES: newer, the page numbers, older."""
    links = []
    if n > 1:
        links.append('<a href="%s">&laquo; %s</a>' % (names[n - 2], newer))
    links.append("Page " + " ".join(
        "<strong>%d</strong>" % k if k == n else '<a href="%s">%d</a>' % (names[k - 1], k)
        for k in range(1, len(names) + 1)))
    if n < len(names):
        links.append('<a href="%s">%s &raquo;</a>' % (names[n], older))
    return '<p class="pager">%s</p>' % " &middot; ".join(links)


def releases_of(site):
    """The top of SITE_DIR's news.html, and its releases, newest first: a list of (id, version, day,
    the article's body, teaser, whether it has comments)."""
    path = os.path.join(site, "news.html")
    try:
        with open(path, encoding="utf-8") as f:
            text = f.read()
    except OSError as e:
        fail("cannot read %s: %s" % (path, e))
    m = re.search(r'<main id="main">\n(.*?)<div class="news-full">\n(.*?)</div>\n</main>', text,
                  flags=re.S)
    if not m:
        fail('news.html has no <div class="news-full"> closed just before </main>')
    articles = re.findall(r"<article\b.*?</article>\n", m.group(2), flags=re.S)
    if "".join(articles) != m.group(2):
        fail('news.html: <div class="news-full"> holds something besides <article> elements')
    releases = []
    for article in articles:
        a = re.match(r'<article id="(v[0-9][\w.-]*)">\n((?:<!--.*?-->\n)*)'
                     r"<h2>(?:Vermilion Editor )?(.*?)</h2>\n"
                     r'<p class="date">(\d{4}-\d{2}-\d{2})</p>\n(<p>.*?)</article>\n$', article,
                     flags=re.S)
        if not a:
            fail("news.html: an <article> without its id, heading, date or text: %s"
                 % article.split("\n")[0])
        said = dict(re.findall(r"<!--\s*(teaser|comments):\s*(.*?)\s*-->", a.group(2)))
        releases.append((a.group(1), a.group(3), a.group(4), a.group(5), said.get("teaser", ""),
                         switched(said.get("comments", "on"), "news.html")))
    return m.group(1), releases


def news_list(top, releases):
    """The list of the RELEASES under TOP, PER_PAGE to a page: {page name: body}."""
    items = []
    for anchor, version, day, body, _, talk in releases:
        page = "news/%s.html" % anchor
        first = re.match(r"<p>.*?</p>\n", body, flags=re.S).group(0)
        # What follows the first paragraph is worth a visit, unless it is the link to GitHub alone.
        more = body[len(first):].count("<p>") > 1
        words = (("Read the rest, or comment" if talk else "Read the rest") if more
                 else "Comment on this release" if talk else "")
        number, _, stage = version.partition("~")
        items.append('<article class="rel" id="%s">\n<div><h2><a href="%s">%s</a></h2>'
                     '<p class="date">%s</p></div>\n<div>%s%s</div>\n</article>\n'
                     % (anchor, page, number + ("<span>~%s</span>" % stage if stage else ""),
                        long_date(day), first,
                        '<p><a href="%s%s">%s</a></p>\n' % (page, "" if more else "#comments", words)
                        if words else ""))
    chunks = [items[i:i + PER_PAGE] for i in range(0, len(items), PER_PAGE)] or [[]]
    names = ["news.html"] + ["news-page-%d.html" % n for n in range(2, len(chunks) + 1)]
    pages = {}
    for n, chunk in enumerate(chunks, 1):
        body = top if n == 1 else top.replace("<h1>News</h1>", "<h1>News, page %d</h1>" % n, 1)
        body += "<div>\n" + "".join(chunk) + "</div>\n"
        if len(chunks) > 1:
            body += pager(names, n, "Newer releases", "Older releases") + "\n"
        pages[names[n - 1]] = body
    return pages


def changelog_pages(body):
    """The changelog's BODY, CHANGES_PER_PAGE releases to a page: {page name: body}."""
    top, *releases = re.split(r"(?=<h2[ >])", body)
    chunks = [releases[i:i + CHANGES_PER_PAGE]
              for i in range(0, len(releases), CHANGES_PER_PAGE)] or [[]]
    names = ["changelog.html"] + ["changelog-page-%d.html" % n for n in range(2, len(chunks) + 1)]
    pages = {}
    for n, chunk in enumerate(chunks, 1):
        page = top if n == 1 else re.sub(r"</h1>", ", page %d</h1>" % n, top, count=1)
        page += '<hr class="between">\n'.join(chunk)
        if len(chunks) > 1:
            page += pager(names, n, "Newer releases", "Older releases") + "\n"
        pages[names[n - 1]] = page
    return pages


def commit_time(root, path):
    """Seconds since 1970 of the last commit that changed PATH, or None outside a git checkout."""
    try:
        result = subprocess.run(["git", "-C", root, "log", "-1", "--format=%ct", "--", path],
                                capture_output=True, text=True, check=False)
    except OSError:
        return None
    out = result.stdout.strip()
    return int(out) if result.returncode == 0 and out.isdigit() else None


def utc_stamp(seconds):
    return datetime.datetime.fromtimestamp(seconds, datetime.timezone.utc).strftime(
        "%Y-%m-%dT%H:%M:%SZ")


def sitemap(entries):
    """The sitemap of ENTRIES, (page name, seconds or None), the front page as the site's root."""
    lines = ['<?xml version="1.0" encoding="UTF-8"?>',
             '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">']
    for page, seconds in entries:
        loc = SITE_URL if page == "index.html" else SITE_URL + link(page, "index.html")
        lastmod = "" if seconds is None else "<lastmod>%s</lastmod>" % utc_stamp(seconds)
        lines.append("<url><loc>%s</loc>%s</url>" % (html.escape(loc), lastmod))
    lines.append("</urlset>")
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
    start = index.find('<main id="main"')
    get = re.search(r'<section class="box get">.*?</section>\n', index, flags=re.S)
    end = index.find("<footer>")
    if start < 0 or end < start or not get:
        fail('index.html has no <main id="main">, no <section class="box get"> or no <footer>')
    before = index[:start].replace(' aria-current="page"', "")
    after = index[end:]

    pages = pages_of(root)
    page_of_path = dict(HAND_WRITTEN, **{path: page for path, page, _ in pages})
    # Each page's source in the repository and the earliest time the sitemap may give it.
    source_of = {page: path for path, page, _ in pages}
    floor_of = {}
    topic_title = {}
    out = {}
    # The boxes at the right of a page, below the one for the download, and the pages with comments.
    beside = {}
    talked = set()
    for path, page, current in pages:
        with open(os.path.join(root, path), encoding="utf-8") as f:
            body, title = convert(f.read(), path, root, page_of_path, page)
        topic_title[page] = title
        out[page] = (body, title, current)

    # Every topic the manual's index lists is one of the pages, and every topic page links back;
    # a topic with a picture shows it after its first paragraph.
    figures = pictures_of(root)
    contents = out["manual/index.html"][0]
    for page, (body, title, current) in out.items():
        if page in figures:
            body = re.sub(r"(</p>\n)", lambda m: m.group(1) + figures[page], body, count=1)
        if page.startswith("manual/") and page != "manual/index.html":
            crumbs = ('<p class="crumbs"><a href="./">Manual</a> &rsaquo; %s</p>\n'
                      % html.escape(title))
            back = '<p class="crumbs"><a href="./">Contents of the manual</a></p>\n'
            out[page] = (crumbs + body + back, title, current)
            beside[page] = manual_box(contents, page)
        if page.startswith("manual/"):
            beside.setdefault(page, box("In the program", [
                "<p>Press F1. The whole manual opens, with a search, and without the internet.</p>"]))
    for href in re.findall(r'href="([a-z0-9-]+\.html)', out["manual/index.html"][0]):
        if "manual/" + href not in out:
            fail("the manual's index lists %s, which has no topic file" % href)

    # The blog: a page per post, signed, then the list of posts and the feed.
    entries = []
    items = []
    now = datetime.datetime.strptime(now_utc(), "%Y-%m-%dT%H:%MZ").replace(
        tzinfo=datetime.timezone.utc)
    posts = []
    for path, slug, day in posts_of(root):
        with open(os.path.join(root, path), encoding="utf-8") as f:
            byline, time, teaser, talk, text = header_of(f.read(), path)
        if posted_at(day, time) <= now:
            posts.append((path, slug, day, time, byline, teaser, talk, text))
    posts.sort(key=lambda p: (p[2], p[3], p[1]), reverse=True)
    newest = []
    for path, slug, day, time, byline, teaser, talk, text in posts:
        page = "blog/%s.html" % slug
        body, title = convert(text, path, root, page_of_path, page)
        newest.append((page, html.escape(title, quote=False)))
        first = re.search(r"<p>.*?</p>", body, flags=re.S)
        summary = first.group(0) if first else ""
        signed = re.sub(r"(</h1>\n)", r'\1<p class="byline">By %s, %s</p>\n'
                        % (byline, long_date(day)), body, count=1)
        crumbs = '<p class="crumbs"><a href="./">Blog</a> &rsaquo; %s</p>\n' % html.escape(title)
        out[page] = (crumbs + signed, title, "blog/")
        if talk:
            talked.add(page)
        source_of[page] = path
        floor_of[page] = int(posted_at(day, time).timestamp())
        entries.append((slug, day, time, title, re.sub(r"</?p>", "", summary),
                        absolute(signed, page), byline))
        href = link(page, "blog/index.html")
        items.append("\n".join(['<article class="post">',
                                '<h2><a href="%s">%s</a></h2>' % (href, html.escape(title)),
                                '<p class="date">By %s, %s</p>' % (byline, long_date(day)),
                                summary,
                                '<p><a href="%s">Read more</a></p>' % href,
                                "</article>"]))
    chunks = [items[i:i + PER_PAGE] for i in range(0, len(items), PER_PAGE)] or [[]]
    names = ["blog/index.html"] + ["blog/page-%d.html" % n for n in range(2, len(chunks) + 1)]
    for n, chunk in enumerate(chunks, 1):
        listing = ['<div>\n<h1 id="blog">Blog%s</h1>' % ("" if n == 1 else ", page %d" % n),
                   '<p class="lead">%s</p>\n</div>' % BLOG_INTRO, "<div>"]
        listing += chunk or ["<p>No posts yet.</p>"]
        listing.append("</div>")
        if len(chunks) > 1:
            listing.append(pager([link(name, names[n - 1]) for name in names], n,
                                 "Newer posts", "Older posts"))
        title = "Blog" if n == 1 else "Blog, page %d" % n
        out[names[n - 1]] = ("\n".join(listing) + "\n", title, "blog/")
    follow = box("Follow the blog",
                 ['<p>New posts come in the <a href="feed.xml">Atom feed</a>.</p>'])
    for page in names:
        beside[page] = follow
    for page, _ in newest:
        others = [linked(*other) for other in newest if other[0] != page][:3]
        beside[page] = box("More from the blog", others + [linked("blog/", "All posts")]) + follow

    # The news: the list of the releases, and a page for each.
    top, releases = releases_of(site)
    news = news_list(top, releases)
    follow = box("Follow the releases",
                 ['<p>GitHub has <a href="%s/releases.atom">a feed of them</a>. The '
                  '<a href="blog/">blog</a> tells the longer stories behind them.</p>' % REPO_URL])
    for n, (page, body) in enumerate(news.items(), 1):
        out[page] = (body, "News" if n == 1 else "News, page %d" % n, "news.html")
        beside[page] = follow
    single = []
    for anchor, version, day, body, _, talk in releases:
        page = "news/%s.html" % anchor
        crumbs = '<p class="crumbs"><a href="../news.html">News</a> &rsaquo; %s</p>\n' % version
        # The text is written for news.html, a folder up.
        out[page] = (crumbs + "<h1>Vermilion Editor %s</h1>\n" % version
                     + '<p class="byline">%s</p>\n' % long_date(day) + framed(body, page),
                     "Version " + version, "news.html")
        single.append(page)
        if talk:
            talked.add(page)
        others = [linked("news/%s.html" % r[0], r[1]) for r in releases if r[0] != anchor][:3]
        beside[page] = (box("Other releases", others + [linked("news.html", "All releases")])
                        + follow)
    body, title, current = out["changelog.html"]
    for n, (page, part) in enumerate(changelog_pages(body).items(), 1):
        out[page] = (part, title if n == 1 else "%s, page %d" % (title, n), current)
        source_of[page] = "docs/CHANGELOG.md"
        beside[page] = follow
    beside["contributing.html"] = box("Ask first", [
        '<p>Not sure where to begin? Ask in the <a href="%s/discussions">discussions</a>.</p>'
        % REPO_URL])

    # The front page's lists of the newest posts and releases, each between its two marks.
    fresh = []
    for anchor, version, day, body, teaser, _ in releases[:3]:
        first = re.match(r"<p>(.*?)</p>", body, flags=re.S).group(1)
        fresh.append('<li><span class="date">%s: %s.</span> %s <a href="news/%s.html">Read more</a>'
                     "</li>" % (long_date(day), version, teaser or first, anchor))
    front = index
    for what, lines in (("posts", [linked(*post) for post in newest[:3]]), ("news", fresh)):
        front, found = re.subn(r"(<!-- newest %s -->\n).*?(<!-- /newest %s -->)" % (what, what),
                               lambda m: m.group(1) + "".join(n + "\n" for n in lines)
                               + m.group(2), front, flags=re.S)
        if found != 1:
            fail("index.html has no <!-- newest %s --> ... <!-- /newest %s -->" % (what, what))

    # The addresses of before the move (2026-12-12) send their readers to the new ones.
    # Two pages that the website had until 0.9.0.
    forwards = {"comparison.html": "features.html",
                "encrypted-projects.html": "blog/away-from-the-keyboard.html"}
    # The roadmap is on GitHub alone.
    forwards["roadmap.html"] = BLOB + "docs/roadmap.md"
    # The Linux guides, on the maintainer's own website since 2026-12-24.
    forwards["guides/index.html"] = GUIDES_URL
    for guide, names_of_pages in GUIDES_MOVED.items():
        forwards["guides/%s/index.html" % guide] = GUIDES_URL + guide + "/"
        for name in names_of_pages:
            forwards["guides/%s/%s.html" % (guide, name)] = "%s%s/%s.html" % (GUIDES_URL, guide, name)
    for page in out:
        if page == "manual/index.html":
            forwards["manual.html"] = page
        elif page.startswith("manual/"):
            forwards["manual-" + page[len("manual/"):]] = page
        elif page == "blog/index.html":
            forwards["blog.html"] = page
        elif page.startswith("blog/"):
            forwards["blog-" + page[len("blog/"):]] = page

    written = []
    with open(os.path.join(site, "index.html"), "w", encoding="utf-8") as f:
        f.write(front)
    for page, (body, title, current) in out.items():
        lists = page in names or page in news
        kind = "article" if page.startswith("blog/") and not lists or page in single else "website"
        head = framed(page_head(before, page, title, description_of(body), kind, page in talked),
                      page)
        # A list is of articles; every other page is one, with the comments below it.
        if not lists:
            body = '<article class="art">\n%s</article>\n' % body
        if page in talked:
            body += comments(page)
        side = "<aside>\n%s</aside>\n</div>\n" % (get.group(0) + beside.get(page, ""))
        mark = up_from(page) + current
        head = head.replace('<a href="%s">' % mark, '<a href="%s" aria-current="page">' % mark, 1)
        os.makedirs(os.path.dirname(os.path.join(site, page)), exist_ok=True)
        with open(os.path.join(site, page), "w", encoding="utf-8") as f:
            f.write(head + '<main id="main">\n' + body + "</main>\n" + framed(side + after, page))
        written.append(page)
    for old, new in forwards.items():
        os.makedirs(os.path.dirname(os.path.join(site, old)) or site, exist_ok=True)
        with open(os.path.join(site, old), "w", encoding="utf-8") as f:
            f.write(forward(new))
    with open(os.path.join(site, "feed.xml"), "w", encoding="utf-8") as f:
        f.write(feed(entries))

    # The menu of languages, and the three pages that are translated.
    if not os.environ.get("SITE_ENGLISH_ONLY"):
        written += site_languages.write_languages(root, site, SITE_URL)

    # The sitemap: every page but the forwarding ones and 404.html, the front page first; a post's time is never
    # before its own, a list of posts takes its newest post's, and the hand-written pages theirs in
    # website/.
    stamps = {}
    found = []
    for folder, _, files in os.walk(site):
        for name in files:
            if name.endswith(".html"):
                found.append(os.path.relpath(os.path.join(folder, name), site).replace(os.sep, "/"))
    for page in sorted(found):
        if page in forwards or page == "404.html":
            continue
        if page in news or page in single:
            path = "website/news.html"
        elif page.split("/")[0] in {l[0] for l in site_languages.LANGUAGES}:
            path = "website/translations/%s.po" % page.split("/")[0]
        else:
            path = source_of.get(page, "website/" + page)
        seconds = None if page in names else commit_time(root, path)
        if page in floor_of:
            seconds = max(seconds or 0, floor_of[page])
        stamps[page] = seconds
    posted = [stamps[p] for p in floor_of]
    for page in names:
        stamps[page] = max(posted) if posted else None
    order = sorted(stamps, key=lambda p: (p != "index.html", p))
    with open(os.path.join(site, "sitemap.xml"), "w", encoding="utf-8") as f:
        f.write(sitemap([(page, stamps[page]) for page in order]))
    print("site_docs: %d pages, %d forwarding pages, feed.xml and sitemap.xml written into %s"
          % (len(written), len(forwards), site))
    return 0

if __name__ == "__main__":
    sys.exit(main(sys.argv))
