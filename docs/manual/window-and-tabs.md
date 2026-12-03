# The window and tabs

## The window
From top to bottom: the menu bar (File, Edit, Search, View, Tools, Help), the document tabs with the editor, and the status
bar. There is no toolbar: every command is in a menu, and the menu shows its shortcut. Hold Alt to see the underlined
access letters in the menu bar. Tools → Compare with Disk (Ctrl+D) shows the active document against its file (see
[Comparing with the file on disk](comparing-with-disk.md)). Tools → Settings… (Ctrl+Comma) opens the Settings window (see
[Settings](settings.md)). Help → Index (F1) opens this manual; Help → About shows the program's icon, version
and licence.

## Size and place
- The window opens at the starting window size of Settings, 1100 x 700 pixels unless you change it, or maximized when
  Start maximized is on (see [Settings](settings.md)). A size larger than the screen is made smaller to fit it.
  Un-maximizing returns to the starting size. Changes in Settings act at the next start.
- Vermilion does not remember the size you leave the window at, or where it was. To keep a size, press Use current
  size in Settings, then OK.
- Where the window appears is up to the desktop: a GTK 4 program cannot place its own window. On Xfce, Window Manager
  Tweaks (in the Settings Manager) decides on its Placement tab: with "Minimum size of windows to trigger smart
  placement" at Large and "At the center of the screen" chosen, every window opens in the middle of the screen.

## Starting
- Vermilion starts with one new document, "Untitled 1", unless Settings say "Reopen the tabs from last time" (see
  below). File → New File (Ctrl+N) opens another. A new untitled document takes the lowest number not in use.
- With Reopen the tabs from last time, the files that were open in tabs when you last quit (File → Quit, Ctrl+Q or the
  window's close button) open again, in the same order, with the same tab active. Untitled tabs do not come back;
  one you saved while quitting does.
- Each file opens as File → Open opens it, so a binary file or a file with a very long line asks first. A file that no
  longer exists, or a name that is now a folder or something other than a file, is skipped, and the status bar names it
  in full after "Not reopened:" (a message too long for the status bar loses its end).
- If Vermilion did not end normally, the question about recovery copies comes first (see
  [Crash recovery](crash-recovery.md)), then the tabs. After a crash the tabs of the last normal quit come back.
- Files named on the command line, or opened with "Open with", open instead of the tabs from last time (see
  [Command-line options](command-line-options.md)). Starting Vermilion again without files while it runs only brings
  its window forward.

## Documents and tabs
- Every tab has the same width. A long name is cut short with "…"; hover over the tab to see it in full.
- A `*` before the name means the document has changes.
- Close a tab with its × button, a middle click on the tab, or File → Close Tab (Ctrl+W).
- When the tab you are working in closes, the tab to its left becomes active (the one to its right if it was the first).
  Closing any other tab leaves the active tab as it is.
- Drag a tab to move it. When there are more tabs than fit, use the arrows at the ends of the tab strip or the mouse wheel
  over the tabs.
- Vermilion never closes a tab on its own.

## Closing with changes
Closing a tab or quitting with changed documents asks Save, Close Without Saving or Cancel; see
[Opening and saving files](open-and-save.md).

When the last tab closes, the window stays open and empty, and the commands that need a document are greyed out until you
open a new one. Quitting from the empty window leaves no tabs to reopen, so the next start shows a blank page.

## The status bar
On the left, messages. On the right, for the active document: the language, the tab width (4 or 8, a setting), the encoding and the line
ending (click either one for its menu; see [Encodings and line endings](encodings-and-line-endings.md)), the line and
column of the cursor (a tab counts as the columns it covers), and INS or OVR (the Insert key switches between inserting and
overwriting).
