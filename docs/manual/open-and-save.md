# Opening and saving files

## Opening
- File → Open… (Ctrl+O) shows the file dialog, which starts in your home folder. The file opens in a new tab. A file that
  is already open just becomes the active tab.
- Before a file loads, Vermilion reads it once from start to end ("Checking “name”… 40%" in the status bar) to find its
  encoding, its line endings and whether it looks like a text file. Then it loads ("Loading “name”… 40%"). The tab cannot be
  edited until the load ends, and the syntax colouring is switched on after it, which keeps big files fast.
- A file that contains NUL characters looks like a binary file. A file with a line longer than 350,000 characters (a setting; see
  [Settings](settings.md)) can make any text editor slow or stop responding. For both, Vermilion asks "Open Anyway" or "Cancel" first. A binary file opened
  anyway is read-only.
- A file with bytes that cannot be shown as text in the encoding it was read in also opens read-only, and the status bar
  says so. A read-only document cannot be saved: File → Save is greyed out.
- When the file is not plain UTF-8 the status bar says how it was read, for example "Opened “name” as Windows-1252". See
  [Encodings and line endings](encodings-and-line-endings.md).
- File → Reload from Disk (Ctrl+R) reads the active document's file again; see
  [Files changed on disk](files-changed-on-disk.md).
- View → Word Wrap switches word wrap on or off for the active document. Every document opens without it.

## Open Recent
- File → Open Recent, under File → Open…, lists the last six files you opened, the newest at the top. Each file is shown
  by its name only, so two files with the same name from different folders look the same.
- A file goes to the top of the list when it opens in a tab: through File → Open…, Open Recent, the command line or
  "Open with", or after the command line has created it. A save that gives a document a new name (Save As, or the
  first save of an untitled document) puts the new name at the top; the old name stays where it was.
- Nothing else changes the list. Asking for a file that is already open only shows its tab, and the tabs reopened at a
  start, recovered documents, files shown only in the Compare window, reloads and a save under the document's own name
  leave the list as it is. A file that fails to load, or that you cancel at the "Open Anyway" question, is not added.
- Choosing an entry opens the file as File → Open… does: a file that is already open just becomes the active tab, and a
  binary file or a file with a very long line asks first.
- If the file is gone, the status bar names it in full, for example "/home/me/notes.txt does not exist", and the entry
  leaves the list. Any other problem (no permission, Cancel at a question) keeps the entry. Vermilion does not check the
  entries when the menu opens.
- **Clear Recent**, at the bottom of the submenu, empties the list at once. An empty list shows a greyed-out "No recent
  files", and Clear Recent is greyed out too.
- Open Recent has no access letter: press Alt+F, then Down twice, then Right or Enter.
- The list is Vermilion's own, not the desktop's list of recent files, and it is saved as soon as it changes, so it
  survives a crash; see [Settings](settings.md), "What Vermilion remembers".

## Saving
- File → Save (Ctrl+S) writes the document back to its file. For an untitled document it asks for a name, like Save As.
- File → Save As… (Ctrl+Shift+S) asks for a name (an untitled document is offered in your home folder) and saves there.
  The tab then shows the new name and the syntax colouring follows the new file type. If the name belongs to a file that is
  open in another tab, Vermilion refuses and says so.
- The status bar shows "Saving “name”… 40%" and then "Saved “name”." The document cannot be edited while it loads or saves.
- Vermilion writes what you see: a file that had no line break at its end does not get one, and a byte-order mark is kept.
  The text goes into a new file beside the original, which is then swapped in, so a failed save leaves the old file as it
  was.
- If the file changed on disk since you opened it or last saved it, Vermilion asks "Save Anyway" or "Cancel". Save Anyway
  replaces the version on disk with yours. Vermilion also tells you about such a change as soon as it sees it; see
  [Files changed on disk](files-changed-on-disk.md).
- If saving fails (the disk is full, the folder is read-only), the document stays unsaved and a message gives the reason.

## Closing and quitting
- Closing a tab with changes asks Save, Close Without Saving or Cancel. Save saves first and then closes (for an untitled
  document it asks for a name; cancelling that cancels the close). Cancel, Escape or Enter keeps the tab.
- Quitting (File → Quit, Ctrl+Q, or the window's close button) asks about each changed document in turn and shows its tab.
  Save and Close Without Saving go on to the next one; Cancel stops the quit.
