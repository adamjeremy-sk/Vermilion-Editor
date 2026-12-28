# Find, Replace and Go to Line
The Search menu contains Find…, Find Next, Find Previous, Replace… and Go to Line…; Find, Replace and Go to Line are
compact windows that remain open while you continue editing, and every command of the Search menu operates on the
active document.

## Find
Find… (Ctrl+F) opens the Find window: type the text and press Enter, or click Find Next, to move to the following
match, whereas Find Previous moves in the opposite direction. When the search passes the end of the document it wraps
around, and the window indicates it; Close, or Escape, closes the window. Text that you selected beforehand, on one line
and no longer than 256 characters, is already entered when the window opens.

- Find Next (F3) and Find Previous (Shift+F3) repeat the search from the menu or the keyboard, even after the window
  has closed, and Shift+Enter in the search box finds the previous match.
- Ctrl+H in the Find window continues in Replace, and Ctrl+F in the Replace window returns to Find.
- Match case restricts the matches to text with identical capital letters.
- Match whole word only accepts a match exclusively when it is an entire word, not part of a longer word: no letter,
  digit or underscore stands beside it.
- A letter is found with the accent it has: `u` does not find `ü`, and `s` does not find `ß`, whereas `é` is found
  whether the file holds it as one character or as a letter followed by its accent.
- Regular expression interprets the text as a pattern, in the syntax of GLib (similar to Perl); with it off, every
  character is literal, including a backslash.
- A pattern that matches places instead of characters, such as `^`, `$` or `\b`, gives Find nothing to select; the
  window then says "Only places without text: for Replace All".
- Every match in the document is highlighted, and the window identifies the current match and the total, for example
  "3 of 12 matches"; an invalid pattern is explained in the window, and nothing is searched. Find, the total, Replace
  and Replace All always agree on what a match is.

## Replace
Replace… (Ctrl+H) opens the Replace window, which offers the same options as Find and an additional field, Replace
with.

- Replace modifies the current match and advances to the following one, and pressing it repeatedly gives exactly what
  Replace All gives, except for matches without a character, which only Replace All fills.
- Replace All modifies every match in the scope simultaneously; the scope, selected above the buttons, is Whole
  document, Selection only (the text that was selected when you opened the window or chose the scope) or All open tabs.
  When the selected text has gone since, because it was deleted or moved, the document was loaded again, or another
  tab is in front, Replace All says so once instead of replacing.
- A replacement is never searched again: which matches there are is determined by the text as it was before the
  operation, so replacing `^` followed by four spaces with nothing removes exactly one level of indentation.
- Replace All with `^` or `$` inserts the replacement at the start or the end of every line: `^` replaced with `> `
  quotes a text. The empty line after the last line break does not count, and a page break within a line does not end
  the line.
- With Regular expression on, the replacement may contain `\1` to `\9` or `\g<name>` for a group of the pattern, `\0`
  for the entire match, `\n` and `\t`, and the case switches `\U`, `\L`, `\u`, `\l` and `\E`. A replacement that names
  a group the pattern does not define, or a character that does not exist, such as `\x{d800}`, is refused with a
  message instead of deleting text, and with Regular expression
  off, the replacement is literal.
- Replace All counts as one step of Undo, however many matches it modifies, so Edit → Undo takes the entire operation
  back.
- In a read-only document, both buttons are unavailable (greyed out), whereas Find operates as usual. Replace All
  remains available for All open tabs.

### In all open tabs
With All open tabs, Replace All first counts the matches in every open document. When more than one has any, a list
shows each of them with its number of matches and a tick box: remove the tick from those that are to stay as they
are, then choose Replace, or Cancel to leave everything unchanged. Two tabs with the same name are shown with their
paths.

- Nothing is saved: every document that was modified has the asterisk of unsaved changes in its tab.
- Each document has one step of Undo of its own, so taking the operation back everywhere takes one Undo in each tab.
- A document that cannot be edited, because it is read-only or is being loaded or saved, is left out, and the message
  at the end names it. It also names a document for which the pattern is too costly.
- Cancel while the operation is running keeps the replacements made so far, and the message names the documents that
  were modified.

### Large documents
On an enormous document, Replace All operates in brief slices so that the application stays responsive: the window
displays "Replacing: 12,000 of about 289,000", the document is locked against editing, and the Replace All button
becomes Cancel. Cancel stops the operation and keeps every replacement made so far, as one step of Undo, and Undo and
Redo do nothing while the operation continues.

Two observations, measured on a text of 50 MB with 289,000 matches, deserve particular attention:
- Replace All took about 10 seconds for the entire document.
- Undoing an especially large operation takes longer than the operation itself, for those 289,000 replacements about one
  and a half times as long, and the window does not respond meanwhile (see Limits below).

Every open copy of such a file additionally occupies memory of its own, approximately two to five times the file's
size, so close every copy that you no longer need.

## Go to Line
Go to Line… (Ctrl+G) asks for a line number, or `line:column`, for example `120` or `120:8`, and the window indicates
the range of available lines. A number beyond the last line moves to the last line and says so; press Enter or click
Go.

## The current line
The line containing the cursor is shaded, so that it is easily visible, and the shade follows the theme;
**Highlight current line** in Tools → Settings…, on the Appearance tab, switches it off (see [Settings](settings.md)).

## Limits
- In one enormous line with numerous matches, at most 200 of the matches visible at the same time are highlighted; the
  total counts all of them.
- Undoing a Replace All in a very large document can take noticeably longer than the replacement itself took, so when
  the document had no unsaved changes before it, File → Reload from Disk (Ctrl+R) is the quicker way back.
- A regular expression that needs too much work on the text, such as `(a+)+` on a long run of the letter a, stops
  the search, and the window shows "Search stopped: the pattern is too costly here" instead of the count; Replace All
  stops at the same point and reports how many matches it replaced. A simpler pattern, here `a+`, finds the same text.
- A regular expression that fails only at the end of a very long line, such as `a+$` on a line of 200,000 characters,
  can hold the window for minutes, because the search starts again at every character of the line; in files with such
  lines, switch Regular expression off or begin the pattern with characters that occur rarely.
- The Find and Replace windows keep no history of earlier searches, so a previous search term has to be typed again.
