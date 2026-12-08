<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk) -->
# fi.md: the readability rule

The documents people read to learn about Vermilion Editor are written to one readability rule, below, and then checked for wording typical of AI-written text by the skill `vermilion-ai-tells` in the folder beside this file (see "The AI-tells pass"). Both were kept in a git-ignored `.scratch/` folder until 2026-12-07, when Adam moved them here (`docs/readability/`).

## The rule (Adam, 2026-12-03, 22:21 to 22:38)
- The user manual (`docs/manual/`) is written with a Gunning fog index of 14 to 16, measured on its running prose. Headings, titles, table rows and list items that are not sentences are not counted.
- Brevity is valued: the same facts in fewer, denser sentences, with exact terms.
- The roadmap (`docs/roadmap.md`) is in the band too since 2026-12-04 (Adam, 19:36), measured 15.5 that day; every edit keeps it there.
- The README and every page of `docs/about/` follow this rule from M2.10 (Adam, 2026-12-04, 19:36 and 19:42; the pages replaced the planned GitHub wiki on 2026-12-07). The README is first cut to 120 lines at most (about 95, Adam 2026-12-07), once the pages are written, and only then rewritten into the band (Adam, 19:46: not before the cut).
- Every other doc (ARCHITECTURE, AI_ONBOARDING, HANDOFF, gate-details, AGENTS, ideas) stays as it is.
- M2.8's docs sweep (step 6) rewrites all 13 manual topics into the band. After that, every sweep that changes a topic measures it again and keeps it in the band.
- The community files `GOVERNANCE.md`, `SECURITY.md`, `CODE_OF_CONDUCT.md` and `CONTRIBUTING.md`, and the pages `docs/contributing-with-ai.md` and `docs/addendum.md`, follow it from M2.11 (Adam, 2026-12-07, 15:54).
- The manual page `src/apps/vermilion/vermilion.1` follows it since 2026-12-06, and the bug tracker `docs/ladybug.md` since 2026-12-07 (Adam, 22:34), where only its opening paragraphs count, since its entries are tables.
- Separate: text in the program (menus, Settings labels) is short phrases, never sentences (M2.8 amendment 2; ARCHITECTURE.md 7.10).

## The method
Fog = 0.4 x (words per sentence + 100 x complex words / words). Running prose is every paragraph and every list item that ends like a sentence (. ! ? or a closing colon), with its wrapped lines joined. Code blocks and HTML comments are dropped; a code span counts as one word, a link as its text. A complex word has three or more syllables (vowel groups; a silent final e, and a final -es, -ed or -ing, not counted), is not capitalised and not hyphenated. A heuristic, about +-1 against a hand count.

## How to measure (from the repository root)
```
python3 -c "import re,sys; exec(re.search(r'\`\`\`\`python\n(.*?)\`\`\`\`', open('docs/readability/fi.md').read(), re.S).group(1))" docs/manual/*.md docs/roadmap.md
```
The manual page is roff, which the script cannot read: convert it to Markdown first (`pandoc -f man -t gfm src/apps/vermilion/vermilion.1 -o /tmp/vermilion.1.md`) and measure that file, whose synopsis lines are not sentences and are not counted.

## The AI-tells pass
After a document is in the band, the skill in `vermilion-ai-tells/` reads it for wording typical of AI-written text: it edits what reads as machine-made itself and lists matters of style for Adam to decide, and the document is then measured again (AI_ONBOARDING.md section 2, item 11). The skill is avoid-ai-writing 3.41.0 by Conor Bronsdon (commit `76f901c`), renamed and its description narrowed to the documents this rule covers; it keeps its own MIT licence (`vermilion-ai-tells/LICENSE`). Its packaged form, `vermilion-ai-tells.skill`, stays out of git in `.scratch/`.

## Baseline (2026-12-03, at `6a4b92e`)
command-line-options 10.1, comparing-with-disk 8.4, crash-recovery 8.6, edit-commands 6.3, encodings-and-line-endings 7.8, files-changed-on-disk 8.0, help 6.2, index 4.8, open-and-save 8.5, search-and-replace 7.5, settings 6.9, shortcuts 7.1, window-and-tabs 8.5 (15 to 19 words per sentence, few complex words).

## The script
````python
import re
import sys


def prose(text):
    text = re.sub(r'<!--.*?-->', ' ', text, flags=re.S)
    text = re.sub(r'```.*?```', ' ', text, flags=re.S)
    # Blocks: a paragraph or a list item, with the lines it is wrapped over joined.
    blocks = []
    for raw in text.split('\n'):
        line = raw.strip()
        if not line or line.startswith('#') or line.startswith('|'):
            blocks.append(None)
            continue
        starts = re.match(r'^(>|[*-]|\d+\.)\s+', line) is not None
        if starts or not blocks or blocks[-1] is None:
            blocks.append(re.sub(r'^(>|[*-]|\d+\.)\s+', '', line))
        else:
            blocks[-1] += ' ' + line
    kept = []
    for block in blocks:
        if block is None:
            continue
        block = re.sub(r'`[^`]*`', 'code', block)
        block = re.sub(r'\[([^\]]*)\]\([^)]*\)', r'\1', block)
        block = re.sub(r'[*_]{1,2}', '', block)
        if re.search(r'[.!?:]["\')]?$', block):
            kept.append(re.sub(r':$', '.', block))
    return '\n'.join(kept)


def syllables(word):
    w = word.lower()
    if len(w) > 4:
        w = re.sub(r'(es|ed|ing)$', '', w)
    if w.endswith('e') and not w.endswith('le'):
        w = w[:-1]
    return max(1, len(re.findall(r'[aeiouy]+', w)))


def fog(text):
    t = prose(text)
    sentences = [s for s in re.split(r'[.!?]+["\')]?(?:\s|$)', t) if re.search(r'[A-Za-z]', s)]
    words = re.findall(r"[A-Za-z][A-Za-z'-]*", t)
    if not sentences or not words:
        return 0.0, 0, 0.0
    hard = [w for w in words if '-' not in w and not w[0].isupper() and syllables(w) >= 3]
    per_sentence = len(words) / len(sentences)
    return 0.4 * (per_sentence + 100.0 * len(hard) / len(words)), len(words), per_sentence


for name in sys.argv[1:]:
    score, count, per_sentence = fog(open(name, encoding='utf-8').read())
    print(f'{score:5.1f}  {per_sentence:5.1f} words/sentence  {count:6d} words  {name}')
````
