# Crash recovery

Vermilion maintains a recovery copy of every document with unsaved modifications, so that after a crash, a power
failure or a terminated process you get your text back, except for what you typed in the last seconds.

## What is copied
- Every document with unsaved modifications, untitled documents included, is copied approximately 5 seconds after you
  stop typing, and at the latest 30 seconds after the first unsaved modification since the previous copy; Vermilion
  writes the copies in the background, without interrupting your editing.
- Before a save that has to write into the existing file (see [Opening and saving files](open-and-save.md)), Vermilion
  makes a copy at once, also of a document that is too large for the usual copies, up to 400 MB.
- A document that is currently loading receives no copy, and neither does a read-only document or a document of more
  than 100,000,000 characters, for which the status bar reports "Too large for recovery copies", until no such document is open any more. A document that grows
  beyond that size keeps the last copy that it had, without what you type afterwards.
- Vermilion deletes a copy immediately when you save, reload or close its document, or take back every modification, and
  the remaining ones when you quit normally. Copies that you kept with Decide Later stay.
- When the system ends Vermilion, at a logout, at a shutdown or with `kill`, it first writes the copies that are not due
  yet, for which it takes about two seconds at most. Against `kill -9` and a power failure nothing can be done, and
  a display server that disappears ends it at once as well.
- If a copy cannot be deleted, the status bar says so, because the next start will offer it again.
- If a copy cannot be written (the disk is full, the folder is unusable), the status bar reports "Could not write a
  recovery copy." once, and "Recovery copies are working again." as soon as every modified document has its copy
  again; the message disappears by itself when no document needs one any longer.

## Where the copies are kept
- The copies reside in your state folder, under `~/.local/state/vermilion/recovery/light/` (or under `$XDG_STATE_HOME`
  when that variable is set to an absolute path); every copy is a file with a random name, so that the name reveals nothing about what you
  were editing, and its permissions let only you read it.
- The folders `recovery` and `light` must be real folders: when a link has taken the place of either, Vermilion refuses
  to use it, so that your unsaved text cannot be redirected elsewhere, and the status bar reports that it could not
  write a copy. A link further up, such as a `~/.local/state` that you keep on another disk, works normally.
- Vermilion does not encrypt the copies: a document from an encrypted or removable drive also receives an ordinary
  copy in your home folder, which remains until Vermilion deletes it as described above, and a copy kept by Decide
  Later remains indefinitely.

## The question at the next start
- When the previous run did not end normally, Vermilion asks about every copy it finds, one at a time, once the window
  is visible. Copies that belong to another Vermilion that is still running, for example in a second session on the
  same account, are left alone. The question names the document, displays "(2 of 3)" when several are waiting, indicates when the copy
  was made and, for a document that belongs to a file, identifies that file and whether it has changed since.
- **Recover** opens the recovered text in a new tab, already marked as modified, so that the following Save writes it.
- **Compare** displays the copy beside its file in the Compare window (see [Comparing
  texts](comparing-with-disk.md)). The question waits while the window is open and returns, about the identical copy,
  when you close it, without Compare if the file has disappeared by then. Compare is available exclusively for a copy
  of a file that still exists: not for an untitled document, and not for a damaged copy. Quitting while the window is
  open keeps every copy that you have not answered for, and the next start asks about them again.
- **Discard** first asks "Delete this copy?": Delete removes the copy permanently, and Cancel returns to the original
  question.
- **Decide Later** (also Escape) keeps the copy unaltered and asks about it again at the following start.
- **Recover All** appears when two or more copies are waiting, and recovers every readable copy, in order, without
  additional questions.
- A copy that cannot be read is called damaged, and for it the only alternatives are Discard and Decide Later.
- When two Vermilions start simultaneously, both ask, and a copy that one of them has recovered or deleted meanwhile is
  passed over by the other, which says so.
- When the last question is answered and some copies were kept, the status bar indicates the number of copies that
  remain.
- When On start in Settings is Reopen last tabs, the tabs of the previous quit open after the last question (see [The
  window and tabs](window-and-tabs.md)), and a file that you have just recovered is not opened a second time.

## A recovered document
- It opens under its own name when it had one; if that file is already open in another tab, also under another name such as
  a link, the text opens as an untitled document instead, and the status bar indicates it.
- The blank "Untitled 1" with which Vermilion starts closes automatically when the first copy is recovered, provided
  that you have not typed in it.
- A recovered document has no undo history; its recovery copy remains, and is renewed continually as you type, until
  you save the document or close it without saving.
- The first Save of a recovered file document examines the file: if the file changed on disk after the copy's text was
  based on it, Vermilion asks "Save Anyway" or "Cancel", as described in [Opening and saving files](open-and-save.md). When
  only its permissions or its name changed, nothing is asked, up to a size of 10 MB.
