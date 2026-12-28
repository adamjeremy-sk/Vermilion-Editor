# Our own parts, and what they gain
Some parts that GTK and GtkSourceView gave us are our own now. The gains, in numbers.

Lower is better, everywhere. ☑ done, in the next version. ◐ under way.

## ☑ Highlighting
| | Before | Ours |
|---|---|---|
| Open a 20 MB C file | 12.0 s | **7.1 s** |
| Memory for it | 433 MB | **133 MB** |

- Same languages, same colours.
- One costly line no longer switches the whole file's colours off.
- GtkSourceView is no longer needed.

## ☑ Spell checking
400,000 misspelt words:

| | Before | Ours |
|---|---|---|
| Check them | 601 ms | **252 ms** |
| Memory | 83 MB | **13 MB** |
| Ignore All | 190 ms | **40 ms** |

- Before: a mark in GTK's text for each word.
- Ours: one list, beside the text.

## ◐ Text area
Not in the editor yet. Numbers so far.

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

## Still GTK's
Windows, menus, dialogs, input methods. Pango shapes the letters.

## How it was measured
- 27 December 2026, Ubuntu 24.04, GTK 4.14, one virtual machine.
- Processor time. Only the 20 MB C file is time on the clock.
- "Before": Vermilion with the part that was replaced.
- "GTK": a plain GTK text view, or Pango's layout for the letters and tabs.
- GTK goes on measuring a large text after it has opened. The table leaves that out.
