# Our own parts, and what they gain
Some parts that GTK and GtkSourceView gave us are our own now. The gains, in numbers.

Lower is better, everywhere.

## Highlighting
| | Before | Ours |
|---|---|---|
| A 20 MB C file is on the screen | 0.95 s | **0.3 s** |
| … and has all its colours | 12.9 s | **3.1 s** |
| Memory for it | 433 MB | **105 MB** |

- Same languages, same colours.
- One costly line no longer switches the whole file's colours off.
- GtkSourceView is no longer needed.

## Large texts
A plain text of 50 MB:

| | Before | Ours |
|---|---|---|
| It is on the screen | 2.0 s | **0.5 s** |
| … and nothing is left to do | 12.4 s | **0.5 s** |
| Replace All, 252,000 matches | 21 s | **1.0 s** |
| Undo of that | 28 s | **0.8 s** |

## Spell checking
400,000 misspelt words:

| | Before | Ours |
|---|---|---|
| Check them | 601 ms | **252 ms** |
| Memory | 83 MB | **13 MB** |
| Ignore All | 190 ms | **40 ms** |

- Before: a mark in GTK's text for each word.
- Ours: one list, beside the text.

## Text area

**A small C file, with colours**

| | Before | Ours |
|---|---|---|
| Open | 23 ms | **14 ms** |
| Type a letter | 6.8 ms | **2.6 ms** |
| Page Down | 3.8 ms | **3.4 ms** |
| Redraw | 1.8 ms | **1.7 ms** |

**A 20 MB text, without colours**

| | GTK | Ours |
|---|---|---|
| Open | 307 ms | **105 ms** |
| Memory | 112 MB | **36 MB** |

**Long lines**

| | GTK | Ours |
|---|---|---|
| Type in a line of 300,000 letters | 99 ms | **38 ms** |
| Measure 40,000 letters and tabs in one line | 2,200 ms | **25 ms** |

How:
- Only the lines in view are measured. The rest is estimated.
- The text is stored in small pieces. Undo goes back to an earlier state, and replays nothing.
- A row that did not change is not drawn anew.

What differs:
- Scrolls line by line.
- All rows are equally high. Tall letters of another script reach a little into the next row.
- A word cut at a soft hyphen shows no hyphen.

What it costs: more code of our own to look after.

## Regression tests against the old one
- The version with GTK's text and ours get the same keys, and we compare what comes out: the text, the file, the cursor.
- The colours of sample files were recorded from GtkSourceView. Every test run compares ours with them.
- Random typing, saving, reloading and Undo, thousands of times, against a simple model of what should happen.
- 188 cases from the faults that rounds of tests have found since 0.9.0. All are run again before a release.
- What differs on purpose is on a list; the main points are above. Anything else that differs counts as a fault.

## Still GTK's
Windows, menus, dialogs, input methods, and the text of the Help window. Pango shapes the letters.

## How it was measured
- 27 and 28 December 2026, Ubuntu 24.04, GTK 4.14, one virtual machine.
- Processor time. The 20 MB C file and the 50 MB text are time on the clock.
- "Before": Vermilion with the part that was replaced.
- "GTK": a plain GTK text view, or Pango's layout for the letters and tabs.
- GTK goes on measuring a large text after it has opened: that is the second line of the 50 MB text. The other tables leave it out.
- "On the screen": counted from the start of the program, on a film of its window. Replace All and its Undo: until the last change on that film.
