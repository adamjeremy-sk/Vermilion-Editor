# Comparing with the file on disk

The Compare window shows two texts side by side and colours the lines that differ: the text in the editor against its
file on disk, a recovery copy against its file, or two files named on the command line. It only shows: nothing you do in
it changes a text or a file.

## Opening it
- **Tools → Compare with Disk** (Ctrl+D) compares the active document with its file. It is greyed out for an untitled
  document, for a file that was deleted or moved on disk, while the document loads or saves, and during a Replace All.
- **Show diff** on the bar that says a file changed on disk, or that it is back on disk (see
  [Files changed on disk](files-changed-on-disk.md)). The bar stays, so Reload and Keep mine are still there afterwards.
- **Compare** in the question about a recovery copy at start-up (see [Crash recovery](crash-recovery.md)).
- `vermilion --diff FILE1 FILE2` in a terminal (see [Command-line options](command-line-options.md)).

There is only one Compare window. A new comparison, asked for in any of these ways, is shown in the same window, which
comes forward. The editor stays usable while the window is open. A Compare window opened over the editor closes when the
editor's window closes.

The window opens tall enough for 36 lines and wide enough for two sides of 80 characters. You can make it smaller; its
size is not remembered.

## What it shows
- On the left the file on disk, on the right the text you hold: the editor's text, or the recovered copy. With `--diff`,
  FILE1 is on the left and FILE2 on the right. The title above each side names it and gives the time of the comparison,
  for example "On disk: main.cpp (12:04:31)" and "In the editor: main.cpp (12:04:31)".
- Lines only on the left are red, lines only on the right are green, and changed lines are yellow on both sides. A grey
  row stands opposite a line that the other side does not have, so the two sides stay level.
- Spaces and tabs count exactly. The encoding and the line endings are not compared: the right end of the status line
  names them, for example "UTF-8, LF on both sides".
- When only one side ends without a newline after its last line, the status text of the last change says so, for example
  "No newline at the end of the file on disk".
- The text has the editor's font, tab width and colour mode, and syntax colours chosen from each side's file name. There
  are no line numbers, and lines never wrap. You can select text, but not type.
- Texts that are the same still open the window, and the status line says "The two texts are identical."

## A snapshot
The window shows the two texts as they were when it compared them; the time in the titles says when. It does not follow
your typing or later changes to the file. **Refresh** (F5) compares again, with the texts as they are now. While it
compares, both sides are empty and the status line says "Comparing...". After the document has been closed, Refresh
says "Cannot compare again: the document was closed."

## Moving between changes
- The window opens on the first change, which has stronger colours than the others: that is the current change.
- **Next Change** (F3) and **Previous Change** (Shift+F3) move to the next and the previous change. Past the last or the
  first change they wrap around, and the status line says so. Both buttons are greyed out when there is no change.
- The status line names the current change, for example "Change 3 of 12: lines 118 to 124 on disk, lines 118 to 127 in
  the editor".
- Both sides scroll together, up and down and sideways.
- Escape, or the window's close button, closes the window.

## Unchanged lines
- A long run of unchanged lines is folded away behind a grey row, for example "52 unchanged lines", on both sides. Three
  lines stay in view before and after every change.
- Click a grey row to show its lines, on both sides at once. The pointer becomes a hand over it.
- **Show All** (F4) shows every folded run; the button then reads **Fold Unchanged**, and F4 folds them all again. The
  button is greyed out when there is nothing to fold.
- Refresh, and every new comparison, start folded again, except while the Find window is open (see below).

## Find
- **Find** in the bar, or Ctrl+F, opens a Find window for the Compare window, with Match case, Match whole word only and
  Regular expression as in the editor (see [Find, Replace and Go to Line](search-and-replace.md)). There is no Replace.
- It searches one side: the one you last clicked in, or the right side before you have clicked in either. Click in the
  other side to search there instead.
- Find cannot see folded lines, so opening it shows every folded run, and so does a new comparison while it is open. If
  you fold with F4 while Find is open, the search starts again on the lines still in view, and the count drops to the
  matches there. F4 again shows everything and brings them back.
- Closing the Find window, with Close or Escape, takes its highlights away; opening it again brings back the same text and
  its matches, unless you have selected text within one line of that side: then the selection is what Find looks for.
  Escape in the Compare window closes both windows.

## When it cannot compare
Both sides stay empty and the status line says why. This happens for:
- a side over 10 MB, for example "Too large to compare: the file on disk is over 10 MB.";
- a file that looks binary, or whose bytes are not valid in its encoding;
- a line longer than the limit set in Settings for opening files, 350,000 characters by default (see
  [Settings](settings.md));
- a side of more than 1,000,000 lines ("Too many lines to compare");
- a file that is missing or cannot be read.

Where more than 10,000 lines differ in one place, that place is shown as one changed block, and the status text of that
change ends with "More than 10,000 lines differ here: shown as one replaced block". A comparison may also do only a fixed
amount of work; places it has not reached by then are shown the same way.
