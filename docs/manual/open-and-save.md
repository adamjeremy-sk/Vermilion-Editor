# Opening and saving files

## Opening
- File → Open… (Ctrl+O) displays the file dialog, which starts in your home folder, and opens the selected file in a
  new tab; a file that is already open merely becomes the active tab, also when you ask for it by another name of it,
  such as a link, a path through a linked folder or a second hard link.
- Files that you drag from a file manager and drop anywhere on Vermilion's window open in the same way, each in its own
  tab and in the order in which they arrive. A dragged piece of text, or a link from a web browser, is inserted into
  the document instead.
- In a file manager, "Open With" → Vermilion Editor opens the selected files exactly as File → Open… does, and when
  Vermilion is already running they open as new tabs in its window, which comes forward. Vermilion is offered for plain
  text, which includes most source and configuration files, and for empty files; whether it becomes the default
  application for these is your decision in the file manager.
- Before a file loads, Vermilion reads it once from beginning to end ("Checking “name”… 40%" in the status bar) to
  determine its encoding, its line endings and whether it resembles a text file. Only then does it load what it read
  ("Loading “name”… 40%"), without reading the file a second time: the tab shows exactly the text that was checked, and
  a change made to the file meanwhile is noticed later like any other (see [Files changed on
  disk](files-changed-on-disk.md)). The tab is not editable until the load ends, and syntax colouring begins
  afterwards, which keeps enormous files responsive. In one enormous line, only the first 2,000 coloured parts
  have their colours, and a line that takes longer than a fifth of a second to examine keeps those found until then.
- A file larger than 100 MB (Large file limit, a setting; see [Settings](settings.md)) can take several times its size
  in memory, so Vermilion asks "Open Anyway" or "Cancel" before it reads such a file at all, and Cancel leaves it
  unread.
- Only regular files open: a folder, a named pipe, a device or a missing path is refused with a message, from File →
  Open… just as from the command line or Open Recent. So are files whose size the system does not know, such as
  `/proc/version`.
- A network share or a disk that does not answer holds up neither the window nor the other files: they open meanwhile,
  and after 5 seconds the status bar names the file, for example "Waiting for “notes.txt”: its disk or network share
  does not answer yet." Such a file opens once it is answered for, at its own place among the tabs and behind the
  active one, so that it does not interrupt you.
- When many files open at once and that takes longer than a second, the others open behind the tab in front, so that
  you can already work there, and the status bar counts them, for example "Opening files: 1200 of 3000". The last file
  comes to the front at the end, unless you have typed, or changed the tab, since. A question that appears while you are
  typing ignores every key except Escape until you have paused for half a second, so that no letter answers it.
- A file that contains NUL characters resembles a binary file, and a file with a line longer than 350,000 characters
  (Long line limit, a setting; see [Settings](settings.md)) can make any text editor slow or unresponsive. For either,
  Vermilion first asks "Open Anyway" or "Cancel", and a binary file opened anyway is read-only.
- Shorter lines can take just as long when the editor has to assemble them from many pieces: thousands of tabs, accents
  piled on one letter, or scripts that alternate from letter to letter. Vermilion estimates that, and asks in the same
  way about a line that takes as long as an ordinary one over the limit ("“name” has a line that takes long to
  display."). It is the same limit, so a higher one in Settings lets such lines through, too. Ordinary Japanese text, which
  mixes its scripts, is not such a line.
- A file with bytes that cannot be displayed as text in the encoding it was read in also opens read-only, and the
  status bar indicates this; a read-only document cannot be saved, so File → Save is unavailable (greyed out).
- When the file is not plain UTF-8, the status bar indicates how it was interpreted, for example "Opened “name” as
  Windows-1252"; see [Encodings and line endings](encodings-and-line-endings.md).
- File → Reload from Disk (Ctrl+R) reads the active document's file again; see [Files changed on
  disk](files-changed-on-disk.md).
- View → Word Wrap switches word wrap on or off for the active document, and every document opens without it. A text
  with an enormous line that is slow to wrap asks first, "Wrap Anyway" or "Cancel".

## Open Recent
- File → Open Recent, directly beneath File → Open…, lists the six most recently opened files, the newest at the top;
  every entry displays the file's name only, so two identically named files from different folders look identical.
- A file moves to the top of the list whenever it opens in a tab, whether through File → Open…, Open Recent, the
  command line or "Open with", or after the command line has created it. A save that gives a document a new name (Save
  As, or the first save of an untitled document) places the new name at the top, and the previous name stays where it
  was.
- Nothing else modifies the list. Asking for a file that is already open merely displays its tab, and the tabs
  reopened at a start, recovered documents, files displayed only in the Compare window, reloads and a save under the
  document's own name leave the list unaltered. A file that fails to load, or that you cancel at the "Open Anyway"
  question, is not added.
- Selecting an entry opens the file exactly as File → Open… does: a file that is already open merely becomes the
  active tab, and a binary file or a file with an excessively long line asks first.
- If the file no longer exists, the status bar names it in full, for example "/home/me/notes.txt does not exist", and
  the entry leaves the list. Every other problem (missing permission, Cancel at a question) keeps the entry, and
  Vermilion does not verify the entries when the menu opens.
- **Clear Recent**, at the bottom of the submenu, empties the list immediately; an empty list displays an unavailable
  "No recent files", and Clear Recent is likewise unavailable.
- Open Recent has no access letter: press Alt+F, then Down twice, then Right or Enter.
- The list belongs to Vermilion, independently of the desktop's list of recent files, and is saved immediately after
  every modification, so it survives a crash; see [Settings](settings.md), "What Vermilion remembers".

## Saving
- File → Save (Ctrl+S) writes the document back to its file, and for an untitled document asks for a name, exactly
  like Save As.
- File → Save As… (Ctrl+Shift+S) asks for a name (an untitled document is offered in your home folder) and saves
  there; the tab then displays the new name, and the syntax colouring follows the new file type. If the name belongs
  to a file that is open in another tab, also through a link or another name of that file, Vermilion refuses and says
  so.
- The status bar displays "Saving “name”…" and then "Saved “name”.". You can continue typing meanwhile: the save
  writes the text as it was when you pressed Ctrl+S, and what you typed since is an unsaved modification. Ctrl+S pressed
  again during a save saves once more when that one ends.
- Vermilion writes exactly what you see: a file without a line break at its end does not acquire one, and a byte-order
  mark is kept. The text goes into a new file beside the original, which then replaces it, so an unsuccessful save
  leaves the previous file intact. A symbolic link stays a link, and the file it points to is the one replaced; when
  the link has pointed to another file since you opened it, or another user placed it in a folder such as `/tmp`, where everybody can write but delete only their own files,
  Vermilion refuses to save, names the file it leads to now, and leaves Save As… to you. The
  new file has the owner, the group, the permissions, the access list and the extended attributes of the old one. Two
  permission bits are not carried over, setuid and setgid, with which a program runs as its owner or its group: Linux
  removes them from a changed file as well, and you can set them again with `chmod`.
- Where that is impossible, Vermilion writes into the existing file: a file with several names (hard links), so that
  all of them keep the same contents, a file whose owner, group or attributes you cannot give to a new one, a file in
  a folder that takes no new files, and one that the system does not let another file replace, as in some containers and
  network shares. It first verifies that the disk has sufficient space and makes a recovery copy of your text, up to
  400 MB, and if the save fails halfway it puts the previous contents back, up to 1 GB. When even that fails, a message says that the file
  on the disk is incomplete, Save As opens immediately so that your text reaches another place, and a bar above the
  text offers Save Again, Save As and Show diff until it has.
- Vermilion then reads the file back to verify it, and a bar above the text appears if it does not hold what you saved
  (see [Files changed on disk](files-changed-on-disk.md)).
- If the file changed on disk since you opened it or last saved it, Vermilion asks "Save Anyway" or "Cancel", and Save
  Anyway replaces the version on disk with yours; Vermilion also reports such a modification as soon as it notices it
  (see [Files changed on disk](files-changed-on-disk.md)).
- If saving fails (the disk is full, the folder is read-only), the document remains unsaved and a message explains the
  reason.

## Closing and quitting
- Closing a tab with unsaved modifications asks Save, Close Without Saving or Cancel: Save saves first and then closes
  (for an untitled document it asks for a name, and cancelling that cancels the close), whereas Cancel, Escape or
  Enter keeps the tab.
- Quitting (File → Quit, Ctrl+Q, or the window's close button) asks about every modified document in turn, displaying
  its tab; Save and Close Without Saving proceed to the next one, and Cancel stops the quit.
- Before either question, Vermilion checks whether the document's file has changed or vanished on disk, which decides
  how the question is worded. A document without modifications whose file can no longer be read is asked about too,
  because its text may exist nowhere else. When that check takes longer than 5 seconds, as on a network drive that has
  stopped responding, it asks the usual question without waiting for the result.
- A document whose save is still under way holds a quit up, and after 5 seconds Vermilion asks Wait, Close Without
  Saving or Cancel. If you close, a write into the existing file still has 30 seconds to end, and a recovery copy of
  your text stays for the next start if it does not.
