# Files changed on disk

Another application can modify a file that is open in Vermilion, for example a formatter, a build, `git checkout`, a
synchronisation tool or another editor; Vermilion continually watches the file of the active tab and informs you, or
acts automatically, as described below.

## What Vermilion does
- **A document without unsaved modifications** whose file is 10 MB or smaller is reloaded automatically, and the
  status bar reports "Reloaded “name” (changed on disk)"; the cursor and the scroll position remain, and so does the
  undo history: one Undo (Ctrl+Z) returns your text from before the reload, after which the bar comes back and saving
  asks before it overwrites the file, even if you have saved in the meantime. The encoding and the line endings return
  with the text. Several reloads without a modification of yours between them count as one step.
  Typing goes on: no key pressed at that moment is lost, and while an input method holds a word that is not finished
  the reload waits for it. A file that another application writes without pause is reloaded every one to two seconds.
- **A document with unsaved modifications** receives a bar above the text: "“name” changed on disk." **Merge** brings
  the file's changes into your text (see below), **Reload** replaces your text with the file's without a further
  question (one Undo returns it; see below for a file that is not text), **Keep mine** retains your text and removes the bar until the file changes again, and **Show diff** displays your text beside the file in
  the Compare window (see [Comparing texts](comparing-with-disk.md)) and leaves the bar visible.
- **A file over 10 MB** is never reloaded without your knowledge, even when the document has no modifications: the bar
  indicates that it is large and was not reloaded, **Reload** reloads it, and **Ignore** keeps the text unaltered.
  This bar offers no Show diff, because the Compare window does not compare files over 10 MB. A file over the Large
  file limit (100 MB, a setting) asks "Reload Anyway" or "Cancel" before Reload reads it, as opening it does.
- **A file that resembles a binary file or contains an excessively long line** is not reloaded by itself either: the bar
  appears, and Reload first asks "Reload Anyway" or "Cancel", exactly as when opening a file. If the detected encoding differs from the document's previous
  one, the status bar indicates it, unless you selected the encoding yourself.
- When the file contains bytes that are not valid text, before or after the reload, the undo history starts anew. A
  file that was text until then is therefore not reloaded by itself: the bar appears, and with unsaved modifications
  Reload asks first and says that Undo cannot bring them back. A document that was opened with such bytes, and is
  read-only for that reason, goes on being reloaded automatically.

## Merging the two
Merge compares both your text and the file with the text you last loaded or saved, and takes every change of the file
into your document, except where you modified the same lines yourself or lines directly beside them: there your lines
stay exactly as they are.
- The status bar reports the result, for example "Merged “name”: 3 changes taken from disk; your lines kept in 1
  place."
- The merged text stays unsaved until you save it, which replaces the file without a question unless a place is still
  undecided, because its changes are already in your text, and one Undo (Ctrl+Z) takes the merged changes back.

Wherever both of you changed the same lines, you decide which version remains:
- The Compare window opens at the first of these places, with the file's lines on the left and yours on the right.
  **Use Left** (Alt+L) takes the file's lines, **Use Both** (Alt+B) places them below yours, and **Keep Mine** (Alt+K)
  leaves yours; after each choice the next undecided place appears (see [Comparing texts](comparing-with-disk.md)).
- Meanwhile the bar remains above the text and counts the places still undecided, while its **Show diff** opens the
  Compare window again and its **Keep mine** retains your lines in all of those places simultaneously.
- Saving while a place is undecided first asks "Save Anyway", "Show Diff" or "Cancel", because your lines would
  replace the file's there and its version would be gone, and closing the tab or quitting mentions these places in its
  question, whereas Save As under another name does not ask, because the original file keeps its version.
- If the file changes once more in the meantime, the bar reports that instead, and another Merge continues with the
  places that are still undecided.

Some details:
- After any Undo that follows a merge, the bar returns and saving asks before it overwrites the file, even if that
  Undo only removed your own latest words, because Vermilion cannot tell the difference. Press Merge again, which
  restores whatever is missing, or answer the question once; after a successful save it does not return.
- Line endings are not merged: if the other application converted them, the status bar mentions it, and saving writes
  those of your document.
- Merge does nothing until you press it. It is not offered for a file over 10 MB or a document that you reopened in
  another encoding, nor, until its next save, for a document whose changed file you answered with **Keep mine**, or for a
  recovered one whose file changed before you recovered it. It is refused, with the reason in the status bar, when the
  file cannot be read, resembles a binary file, has acquired a different encoding or is still being written.

## When nothing happens
Saving from Vermilion, `touch`, and an application that writes the identical text again produce no visible reaction,
because Vermilion compares the file's times and size, then its contents, and acts exclusively when the text actually
differs. A file whose modification time was set back after a change, as `cp -p` and some synchronisation tools do, is
noticed all the same, whereas other permissions or another name alone are no change. What Vermilion compares with is the text it last loaded or saved, never a later examination of
the file.

## A save that the file does not hold
Every save concludes with Vermilion reading the file back and comparing its contents with your text, because the two
can differ when a failing disk or an unreliable network folder stored something other than what was written, or when
another application wrote over the file at precisely that moment. The document only counts as saved once they match.
- Otherwise your text remains in the tab as an unsaved modification, with its recovery copy, and the bar reports "“name”
  was saved, but the file holds something else." **Save Again** repeats the save and the comparison, **Reload**
  replaces your text with the file's after a question, and **Show diff** displays the two side by side, except for
  files over 10 MB.
- If the file cannot be read back, or the disk does not answer within five seconds, the document likewise remains
  unsaved, and the status bar reports "“name” was saved, but the file could not be read back." When the answer arrives
  afterwards and the file matches, the document is marked as saved, unless you have modified it in the meantime.
- Closing the tab or quitting during a save waits for this comparison, and is cancelled when the comparison fails, so
  that you can decide what happens to your text. A disk that does not respond cannot prevent Vermilion from quitting:
  after five seconds it asks about each document whose save has not finished, modified or not.

## A file that was deleted or moved
- The tab keeps its text and acquires the `*`, because the text now exists exclusively in Vermilion, and the status
  bar reports "“name” was deleted or moved on disk".
- Closing the tab or quitting asks "Save “name” before closing?", and Vermilion retains a recovery copy (see [Crash
  recovery](crash-recovery.md)).
- The same applies when something else has taken the file's place: a folder, a pipe, or a link that leads nowhere. When
  the file exists but can no longer be read, the status bar reports "“name” changed on disk and cannot be read", and
  closing asks as well.
- If the file reappears, a document without modifications is reloaded automatically; otherwise the bar reports "“name”
  is back on disk after it was deleted or moved." **Reload** takes the file's text, **Keep mine** keeps yours, marked
  as modified so that Save writes it, and **Show diff** compares the two.
- Save operates as usual and writes the file again at its original location.

## Which tabs are watched
Exclusively the active tab is watched continually; a tab in the background is examined when you activate it, every tab
is examined when you quit, and a tab is examined when you press its close button. Quitting with a document whose file
also changed on disk adds "This file also changed on disk." to its question. Network and synchronised folders may
deliver no notifications, so Vermilion also looks at the active tab's file every five seconds.

## Saving over a changed file
If a file changed on disk since you opened or last saved it, saving asks "Save Anyway" or "Cancel" (see [Opening and
saving files](open-and-save.md)). While a question about a document is open, its text is neither reloaded nor
merged, so that Save Anyway writes the text that you were asked about; a Reload or Merge that was still reading the file
continues after your answer, unless that was to save. After **Keep mine** or **Ignore**, this question does not reappear for that
particular version of the file.

## File → Reload from Disk (Ctrl+R)
This command reloads the active document from its file manually, even when the file did not change, and the status bar
reports "Reloaded “name” from disk".
- A document with unsaved modifications, or whose file was deleted in the meantime, first asks "Discard your changes and reload from disk?", which prevents an
  accidental loss of your editing. One Undo (Ctrl+Z) returns the discarded text all the same.
- A file over the Large file limit (100 MB, a setting; see [Settings](settings.md)) first asks "Reload Anyway" or
  "Cancel", as opening it does; the question below about files over 10 MB is then not asked.
- A document without modifications whose file is over 10 MB asks "Reload “name” from disk?" with a box "Do not ask
  again"; with the box ticked, Reload proceeds, and every subsequent large file reloads without the question.
- The command is unavailable (greyed out) for an untitled document, while the document loads or saves, and during a
  Replace All.
- Cancel, Escape and the window's close button leave everything unaltered.

To inspect the differences before reloading, use Tools → Compare with Disk (Ctrl+D), which colours every line that
differs; see [Comparing texts](comparing-with-disk.md).

## The setting
The "Do not ask again" box is stored in the settings file, `~/.config/vermilion/settings.ini` (or under
`$XDG_CONFIG_HOME`), as `confirm_large_reload` in the group `[files]`, and setting it to `true` restores the question.
The Settings window offers it as well, as Ask before reloading files over 10 MB on the Files tab (see
[Settings](settings.md)). A settings file that cannot be read is ignored for that run: Vermilion applies the default
(ask) and indicates it in the status bar.
