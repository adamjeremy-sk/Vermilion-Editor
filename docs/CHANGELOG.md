<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk) -->
# Changelog
Every release of Vermilion Editor, newest first.

## 0.10.0 (2026-12-28)
> **About "Fixed" in 0.9.0 to 0.10.0:** these lists hold every fault we corrected while making a release, including in new code that was never published. That was inaccurate: correcting those is ordinary development, and listing them as fixes suggests you had bugs that you could never have had. We have left the lists as they were. From 0.10.1 on, "Fixed" lists only faults that were in the release before.

The editing window is our own now, from the text and its Undo to the colours. Files look as they did; typing, Undo and Replace All are faster, and large files open many times faster. Four more rounds of tests found 154 faults, most of them in rare cases; this version corrects all but one, which lies in GTK.
### Added
- Language files of your own, for the colours of a language that Vermilion does not know: with Personal language files in Settings, Editor tab, it reads the `.lang` files in `~/.config/vermilion/languages/`. The box is off until you turn it on, and until then Vermilion does not look for the folder.
- Replace All works in all open tabs too: a list shows how many matches each has, and you tick the ones you want.
- Scope lens, a box in Settings, Editor tab: the block of code around the cursor stands on a pale band, soft or stronger, and every line outside it is dimmed. The block is found from the indentation, in any language. It is off until you turn it on.
- Undo works across a reload. When a file changed on disk and was read again, one Undo brings back your text from before, and every step before that stays. The bar returns then, and saving asks before it writes over the file, also when you have saved in between.
### Changed
- Settings have a Writing tab: typewriter mode, the list of words and spell checking moved there from the Editor tab, and what belongs together stands in one row. Your settings stay as they are.
- The text, its Undo, highlighting and all of the editing window are our own now, with the same languages and colours, and GtkSourceView is no longer needed. A text of 50 MB is on the screen after half a second instead of 2, and nothing goes on in the background after that, where it took 10 seconds more. A C file of 20 MB has all its colours after 3 seconds instead of 13, with a quarter of the memory. Replace All with 252,000 matches takes 1 second instead of 21, and its Undo less than one instead of 28. To build it, `libpcre2-dev` is needed and `libgtksourceview-5-dev` is not.
- A file with one enormous line can be edited: a letter typed in a line of 180,000 characters takes less than half the time it took, and the window no longer stands still.
- You can go on typing while a large document is saved; the window no longer stops at the start of a save, nor for a recovery copy.
- The text scrolls by whole lines, and all lines are equally high: a tall letter of another script reaches a little into the next line.
- Undo takes a word back together with the blank after it.
- A double or triple click leaves the cursor at the end of what it selects, so Shift and an arrow key go on from there.
- Text stays selected in a tab when you select something elsewhere.
- Pasted text with the line ends of Windows or of old Macs gets the document's at once.
- A file with millions of short lines opens without a question about memory, because a line costs almost none any more.
- Language files that you made for GtkSourceView are no longer found in its folder. Copy them to `~/.config/vermilion/languages/` and turn Personal language files on.
- The program is a third smaller: its language files are compressed, and each is unpacked when it is used.
- Lines stay selected after Tab and Shift+Tab, so you can press the key again.
- The Compare window draws its text itself. In long files Show All and Find answer at once, it needs a third less memory, and lines with Japanese or Arabic letters no longer push the two sides apart.
- When many files open at once, the window goes on drawing and answering keys, the status bar counts them, and what you type stays in the tab where you type it. Until now the window stood still, with 1,000 files for a quarter of a minute.
- A line that is short enough but takes long to display, with thousands of tabs, piled accents or scripts that alternate from letter to letter, asks before it opens, as one over the Long line limit does. So does Reopen as, when the text has an enormous line in the other encoding, and Word Wrap, when a line takes long to wrap.
- A paste, and Compare with Clipboard, give up after 5 seconds when the program that holds the clipboard does not answer, and say so.
- An upgrade of the .deb leaves the two apt files that it wrote as you have changed them, and a source that you put in a comment stays off after an upgrade of Ubuntu. On a release that the PPA does not build for, the package switches its source off instead of removing it, so that the updates come back with the next release.
- A document over 100 million characters keeps its last recovery copy, and the status bar says that no newer one is written.
- Spell checking a long text takes less than half the time and a sixth of the memory.
### Fixed
- An input method, such as those for Japanese or Chinese, could leave its unfinished word in the wrong place or lose it when you clicked, saved, switched tabs or when the file was read again.
- Text in some fonts and scripts was drawn a little beside where the cursor and the selection were.
- Save Anyway wrote over a version of the file that had come while the question was open, and that you had not been told of.
- The place in the text, the encoding and the line ends come back with an Undo behind a reload.
- Copying a large text to the clipboard took over a gigabyte of memory.
- A tab opened with others at the start could move your view when its file came in after you had begun to work.
- Alt+Left and Alt+Right, which move a word, could lose or double some letters when a part of the word was selected.
- A paste that took a moment to arrive went to where the cursor was by then. It goes where you asked for it now, and one that does not arrive whole is reported.
- Letters typed while files were opening could land in another file, or answer a question that came up at that moment.
- A file whose time was set back after a change, as `cp -p` does, was taken for unchanged, and a save wrote over it without asking.
- Messages about recovery copies stayed after their reason had gone.
- A personal language file with a costly pattern, or an enormous line, could stop the editor for a long time.
- Ordinary Japanese text was asked about as a line that takes long to display.
- Settings, recent files and default programs that another program or a second Vermilion had changed meanwhile were written over with older ones. A key with a language in brackets in the settings file was dropped.
- `--revert-default` forgot your earlier programs when the list of default programs could not be read.
- `..` behind a link opened the wrong file.
- The .deb took a source of the PPA that was switched off for one that is read, and then no updates came. Purging it could remove an entry of your own when a remark in it named the PPA.
- Replace, one match at a time, now and then did not select the next match.
- Ctrl+End, Ctrl+Home, Go to Line and Find could show another place than the cursor's while a long text was still being measured.
- Undo after text was moved with the mouse left it there twice. One Undo takes the move back now.
- A wrong question of a screen reader, about a place outside the text, ended the program.
- Comparing files with a few enormous lines held the window up for seconds and took 1.5 GB of memory.
- "Discard and Reload" could do nothing while another program kept writing to the file.
- Changing many selected lines at once, and taking that back, took up to half a minute.
- In the Compare window, the right side could turn blank after Use Left. A comparison with part of a line never came to an end when only one side ended with a line break. A row below the last fold had a number.
- A file with a colon in its name, such as `backup-12:30.txt`, opens from the command line.
- A file opened at the moment when Vermilion ends opens in a new window. Until now it could be lost.
- Vermilion started with its output closed no longer ends at once.
- `--make-default` and `--revert-default` leave as they were the types that you had given to Vermilion yourself, and no longer undo what another program changes in the list at the same moment. The same holds for the settings and for a word list that other programs write to.
- A message about the settings or about recovery copies is no longer covered by "Opened ..." at the start.
- The program no longer ends when a screen reader asks for a window that has just been closed, or for a list of more than 128 fonts in the settings.
- The memory of a large text that is closed, of a paste and of each closed tab is given back.
- One very long line switched the colours of the whole file off. Now the file keeps them, and the line has them in its first part.
- A comment of many lines could turn black after an insertion above it.
- Page Down, held down, sometimes jumped back a page.
- In a file with bytes that are not text, the text between two of them was shown as codes too. It stays readable now.
- Reload could take unsaved text for good, without a word, when the file had bytes that are not text. Vermilion asks first now and says so, and a text that you have open is no longer exchanged for such a file by itself.
- Save Anyway could write the other program's text when the file changed right before you saved. While a question about a document is open, its text stays as it is.
- After a merge, a line that you moved, cut or pasted could lose its place: a save then undid another program's deletion without asking, or Use Left kept both versions.
- A change to a file, or its deletion, while it was being opened went unnoticed.
- A file opens in the tab that it already has also when you name it by a link, a linked folder or a second hard link.
- Files on some network shares and other unusual file systems could be opened but never saved.
- Enter deleted the spaces and tabs behind the cursor, so that a Python line lost its block. Now it takes nothing away, copies only spaces and tabs, and indents also where it replaces a selection.
- Ctrl+Shift+X writes numbers of any length rightly, and the hyphen of a date is no minus.
- In the Replace window, Tab goes from "Find what" to "Replace with". Enter pressed quickly in Find and Replace counts every time.
- Paper and preview had hyphens that are not in the text, where a very long word was broken.
- A blank between a Hebrew or Arabic word and a Latin one was drawn on the wrong side.
- A search with a costly regular expression, or a file with many costly lines, could stop the window for many seconds.
- Text copied from the Compare window had captions and empty lines in it that are in neither file. Its dark rows are darker, so that comments can be read on them.
- A recovered document can be merged when its file changes later, and the question after a crash no longer says that the file has changed when a merge had already taken its changes in.
- Where a disk knows no file locks, a second Vermilion could take the recovery copy of one that was still running.
- With a relative path in `XDG_STATE_HOME`, no recovery copies were made. Such a path is ignored now, as the specification asks.
- `/dev/stdin` and the like showed a file of the running editor instead of yours.
- "Create it?" on the command line makes the file that it named, and no other. A name that ends in a slash is a folder and is not asked about.
- Undone steps that nothing leads back to, and the memory of many closed tabs, are given back.
- After a logout, a shutdown or `kill`, the text of the last seconds was in no recovery copy. The copies are written first now.
- "Save", answered while another encoding was still being read with Reopen as, was refused, and the text went. The last answer counts now.
- After a crash, a file of which only the permissions had changed was taken for a changed one.
- In the Compare window both sides go equally far to the right, also when the lines of one are shorter.
- Characters that show nothing in a file name are made visible, unless a script or an emoji needs them.
- A page break takes the place of what is selected.
- `--make-default` waited for ever when the list of default programs was a pipe, and the .deb did not install where apt's folders were missing.

## 0.9.2 (2026-12-26)
> **About "Fixed" in 0.9.0 to 0.10.0:** these lists hold every fault we corrected while making a release, including in new code that was never published. That was inaccurate: correcting those is ordinary development, and listing them as fixes suggests you had bugs that you could never have had. We have left the lists as they were. From 0.10.1 on, "Fixed" lists only faults that were in the release before.

A second round of tests found 47 faults in 0.9.1, most of them in rare cases. This version corrects them by their causes, and counts and completes words.
### Added
- Tools > Statistics counts the words, characters and lines of the text and of what is selected, and keeps up while you write.
- A word count in the status bar, off until you turn it on in Settings, Appearance tab.
- Ctrl+Space lists the words of your open documents that complete the one you are typing. With a box in Settings, Editor tab, the list also opens by itself after two letters.
### Changed
- Find, the number of matches, the highlighting, Replace and Replace All now go through one search of our own, so they always agree. Until now there were three, and they did not. Without Match case, `ß` is no longer found by `s` or `ss`, nor `ﬁ` by `fi`.
- When a link leads somewhere else than when you opened the file, or somebody else put it into a shared folder such as `/tmp`, a save is refused and names the file the link leads to now. Save As is there for the rest.
- A file whose number of lines would take more memory than the Large file limit allows for asks before it opens, however small it is.
- `install.sh` installs nothing when files that are not Vermilion's are in its way, and names them.
- Undo and Redo of a very large Replace All take about half the time and a tenth of the memory: 289,000 replacements in a text of 50 MB needed 5 GB until now.
- Where neither an editor nor a display answers, the command says so and ends, instead of creating a file and then failing.
### Fixed
- A save that ran out of space on some file systems (btrfs) could leave half of the old text and half of the new one. The space is checked first now, and if a file is left incomplete after all, a message says so and Save As opens at once.
- A save on a full disk took all the space that was left and kept it. A save over sshfs took the old file away before the new one was in place. A save of a file that Samba or NFS had lent to somebody failed at once; it now waits for a moment. So does opening one.
- A file that was deleted could not be saved again where the file system knows no permissions, and one that only you could read could still come back readable by everybody.
- Quitting without saving while a save waited for its disk deleted the recovery copy, and the file was never written.
- Ctrl+S during a save was forgotten, although the status bar said "Saved". It now saves once more.
- A save that was killed left its whole text in a hidden file beside the document. The next save there removes it.
- "Add to Vermilion's Dictionary" deleted every line of the word list that it could not read. It only adds its line now.
- Replacing with `\x{d800}`, or another number that is no character, deleted the matches. It is refused now.
- In a text with `ß` or a ligature, Find and Replace took the wrong letters, and Replace All took letters off their accents. `^` and `$` no longer match around a page break. Replace no longer passes over a match that touches the one before.
- Find Previous stopped the window for up to minutes in a line with many matches that touch, and so did typing in such a line.
- Opening Find or Replace dropped the selection in the text.
- The dots under misspelt words were missing below certain lines, such as one in Hebrew or Arabic that ends with a full stop.
- The right-click menu could stick on its Language page after Check Spelling was switched off and on, and end the program.
- A file that is written without pause was shown from its top after each reload. The view and the cursor now stay where they are, also when another program empties the file and writes it again slowly.
- A file is still watched when a folder on the way to it is exchanged or a link on the way leads elsewhere.
- "Keep mine" had to be pressed twice in one case.
- In the Compare window, Use Left and Use Both with the clipboard could join two lines. After the file had changed again during a merge, it said that every place was decided. After Save As it still showed the old name. A few very long lines that differ in every word stop it for a shorter time.
- The memory of a closed Compare window, and of each copied text, is given back.
- The program no longer ends when the system refuses it another thread, or a file larger than `ulimit -f` allows.
- File names with marks that reverse the direction of writing are shown with a code in their place, and very long names lose their middle, in the window as in the terminal. One name of 100,000 characters stopped the window.
- The terminal shows letters with accents also when the language is chosen in Settings and the system has the locale C.
- A file that appears while the terminal asks "Create it?" is opened, not refused.
- "Could not write a recovery copy." goes away when it is no longer true. A copy that another window has recovered meanwhile is no longer called damaged.
- An upgrade of the .deb turned a PPA on again that had been switched off with a `#`, or whose entry had been deleted from a file with other entries.
- In the light looks, empty boxes looked ticked on a desktop with a dark GTK theme such as Yaru-dark.
- Screen readers now hear a name for each control of Settings and of the Compare window.
- Printing a range without pages says so, and a page printed twice counts twice.
- `install.sh` works when the system's loader prints a warning, and refuses an `XDG_DATA_HOME` with a line break.

## 0.9.1 (2026-12-25)
> **About "Fixed" in 0.9.0 to 0.10.0:** these lists hold every fault we corrected while making a release, including in new code that was never published. That was inaccurate: correcting those is ordinary development, and listing them as fixes suggests you had bugs that you could never have had. We have left the lists as they were. From 0.10.1 on, "Fixed" lists only faults that were in the release before.

A round of tests that tried to break 0.9.0 found 56 faults. This version corrects them, and holds the recipes for packages for Fedora, RHEL 10, openSUSE, Debian and Arch, which follow it.
### Changed
- Typing goes on while a file is saved. Until now the document was locked, and what was typed then was lost.
- Replace All works with patterns that match a place, such as `^` and `$`: replace `^` with `> ` to quote every line.
- The command that opens a file that does not exist asks "Create it?" itself, not the editor that is already running. When no name is left after the question, it ends without opening a window. It asks nothing where no window can open, and creates the file that a dangling link leads to.
- A message in the status bar goes after 20 seconds, except for one about recovery copies or the settings file.
- An upgrade of the .deb leaves the PPA as you set it: turned off stays off, and deleted stays deleted.
### Fixed
- Text typed at the top of a file with a byte-order mark went in front of the mark: a UTF-16 file no longer opened as text afterwards. The mark is no longer part of the text.
- Undo after Save as > UTF-16 or UTF-8 with BOM took the byte-order mark out of the file.
- A save that cannot make a new file, as for one that belongs to somebody else, wrote into the old one, and a failure half way left it cut off. A recovery copy is now made first, and the old contents are put back. The bar that offered to replace your text with the cut-off file is gone.
- Quitting while a slow disk is still being written asks whether to wait. If you quit all the same, the file is written to its end, or your text is offered at the next start.
- A character that the chosen encoding does not have is named together with its line, and the file is not touched. Some invisible ones (U+E0000 to U+E007F) were left out without a word. A text with a paragraph separator (U+2029) can be saved.
- Another program's write during a save is noticed before the save replaces the file. Saving onto a pipe is refused, and no longer locks the document. A deleted private file does not come back readable by everybody.
- Pasted text with Windows line breaks, and a new line in a file with CR line endings, no longer make the save report that the file holds something else. `\n` in a search finds every line break of a file with Windows line endings.
- Replace All changed what it had itself written: replacing `^` and four spaces with nothing took away every level of indentation. It left out matches that touch each other, and stopped at patterns such as `, ?`.
- Replace All with "Selection only" changed the whole document when the selected text had gone since: deleted, moved, or loaded again because another program had written the file. With another tab in front it changed that one. It now says that the selection is gone. A correction chosen from the spelling menu could take the place of the whole text in the same way.
- Two editors in two sessions of the same account took each other's recovery copies and deleted them.
- A change to a file that you opened through a link is noticed at once, also when it lies in another folder.
- A file that disappears behind a link, or whose place a folder takes, counts as deleted: closing asks before the last copy of the text goes. So does a file that can no longer be read.
- Recovery copies come in time while the window is busy, and also for files dated before 1970. A copy with a damaged title no longer ends the program under a screen reader.
- Reload on the bar above the text needed gigabytes of memory with a file of a few megabytes.
- Replace All without Match case took the wrong letters in a text with a ligature (ﬁ), and an ß for an s.
- Keys pressed while a file is reloaded by itself are no longer lost. A file that is written without pause is reloaded, too.
- Ctrl+W and Ctrl+Q right after a large file has opened no longer wait for half a minute.
- Typing beside thousands of matches that touch each other, and a misspelt word of thousands of letters, no longer stop the window.
- The Compare window ended the program when Refresh was held or `vermilion --diff` ran in a loop. Use Left and Use Both no longer join two lines at the end of a merged text. A comparison of a selection says when its document was loaded again, instead of comparing the whole document. An image on the clipboard no longer counts as empty text.
- Copy, Cut and Paste work after a right click without a selection.
- The zoom keys of the Help window work before the first click in the page.
- The question in the terminal no longer stops an editor started in the same terminal with `&`, and after Ctrl+C nothing reads what is typed there.
- Language in Settings works when programs are started with the locale C, as long as any other locale is installed, and for an install in a folder of your own.
- `--revert-default` restores the whole list of programs, not only the first.
- `settings.ini` stays a symbolic link when it is one.
- The memory of a closed document is given back.
- `install.sh` takes its files away again when it cannot finish, and puts back a program of that name that was there before. `--uninstall` says which files it could not delete, and removes an install whose path holds `..`. It can be started with `sh`.
- Smaller ones: the name in the message when Save As fails, the warning about an unreadable settings file, which "Opened" covered at once, the number of pages after printing a range, dialogs with very long file names, line breaks in file names, Apply in Settings while a number is typed, and files such as `/proc/version`, which opened empty.

## 0.9.0 (2026-12-24)
> **About "Fixed" in 0.9.0 to 0.10.0:** these lists hold every fault we corrected while making a release, including in new code that was never published. That was inaccurate: correcting those is ordinary development, and listing them as fixes suggests you had bugs that you could never have had. We have left the lists as they were. From 0.10.1 on, "Fixed" lists only faults that were in the release before.

The version goes from 0.1.8 to 0.9.0 because almost everything that the 1.0.0 needs is in it now.
### Added
- A new look, and it is the default: rounded, flat controls in the style of GTK 4, light or dark as your desktop is. The look so far stays, as Classic System, Classic Light and Classic Dark in Settings, Appearance tab.
- Typewriter mode, in Settings, Editor tab: the cursor's line stays in the middle of the window while the text moves past it. A second box, Centre on a click, does the same for a click with the mouse. Both are off until you turn them on.
- Merge, on the bar that appears when a file changed on disk while you were editing it: the file's changes go into your text, and where you changed the same lines you decide in the Compare window, one place after the other. Until all of them are decided the bar counts them, and a save asks first. One Undo takes the merge back, and after any Undo the next save asks before it writes over the file.
- The Compare window takes changes into the document on its right, from the file, the last tab or the clipboard: buttons beside each change, and Use Left (Alt+L) and Use Both (Alt+B) for the current one. Ctrl+Z takes the latest choice back.
- The Compare window has line numbers, marks the words that differ within a changed line, and says so when one of the two texts has changed since the comparison.
- Files dragged from a file manager and dropped on the window open, each in its own tab.
- File > Print... (Ctrl+P) and File > Print Preview (Ctrl+Shift+P), and Edit > Insert Page Break (Ctrl+Enter).
- View > Zoom In, Zoom Out and Normal Size (Ctrl++, Ctrl+-, Ctrl+0, or Ctrl and the mouse wheel).
- The menus, windows and messages in German, Spanish, French, Indonesian, Brazilian Portuguese and Russian: in your system's language, or in the one chosen with Language in Settings, Appearance tab. The manual stays in English. Each translation is a first version that no native speaker has read yet, and Settings has a link for reporting what is wrong or sounds odd.
- Tools > Rearview Diff (Ctrl+Shift+D) compares the active document with the last tab you were in, which carries a small folded corner.
- Tools > Compare with Clipboard compares the selection, or the whole document, with the text on the clipboard.
### Changed
- The Tab key types a tab in makefiles and in files that are indented with tabs, and Indent with in Settings, Editor tab, chooses for every other text. Until now it always typed spaces. The status bar shows which it is.
- Moving a line with Alt+Up and Alt+Down, now in the Edit menu too, no longer leaves it selected.
- The Compare window folds only stretches of ten or more unchanged lines, until now four, and opens no larger than the screen.
- Colour mode in Settings is named Theme. A light or dark mode that you chose in an earlier version keeps its look; System now picks the new Light or Dark, and Classic System the ones it picked before.
- The files in an encrypted disk image open in tabs like any other. Version 0.1.8 refused them.
- Ctrl+Shift+D, the key of Rearview Diff, no longer opens the GTK Inspector, a tool for developers. Ctrl+Shift+I still does.
### Fixed
- When a file does not hold what was just saved, as on a failing disk or a faulty network share, the tab keeps your text and a bar offers Save Again, Reload and Show diff. Until now such a file was reloaded over the text. Saving while a tab or the window closes waits for the same check.
- Text that Undo brought back after a save could count as saved: the tab showed no mark, and closing asked nothing. The text itself now decides whether a document is saved.
- Undo works directly after a Replace All. Until now Ctrl+Z did nothing there before something was typed.
- Undoing a Replace All with thousands of matches no longer stops the window for seconds.
- A save through a symbolic link replaces the file it points to only once the new one is complete, as every other save does. Until now it wrote into the old file, which a full disk or a crash at that moment could leave cut off.
- A save in place that fails halfway, as for a file with several names on a full disk, leaves the document marked as unsaved, with a recovery copy.
- A text with a paragraph separator (U+2029), an invisible character that sometimes comes with pasted text, is no longer changed by a save: the save is refused, and the message says how to find the character.
- After a menu closes, the keyboard goes back to the text: what was typed next was lost until a click.
- A network share that does not answer no longer freezes the window at a start, in File > Open Recent or for a name on the command line. The other files open at once, the status bar names the one still waited for, and it opens in its place when it answers.
- A quit while the Compare window displays a recovery copy no longer empties the list of tabs to reopen.
- `vermilion --diff` no longer freezes an open editor when one of its files lies on such a share.
- Replace and Replace All no longer change a read-only document, which could not be saved afterwards.
- On a system in another language than English, spell checking treated many kinds of code as plain text and marked words outside comments and strings.
- On a busy computer the Help window could stop short of the heading or the match it scrolled to.

## 0.1.8 (2026-12-20)
### Added
- Spell checking, off until Check spelling in Settings, Editor tab, turns it on for every document, or Tools > Check Spelling for the active one: a dotted red line marks each misspelt word in the comments and strings of code and in all of a text.
- The right-click menu of a misspelt word offers up to five corrections, Add to Vermilion's Dictionary, Add to Personal Dictionary and Ignore All, and its Language submenu sets the document's own language.
- Tools > Next Misspelt Word (F7) and Previous Misspelt Word (Shift+F7) select the next or previous marked word, going round the ends of the text.
- The Editor tab of Settings chooses the spelling language and whether Vermilion's word list, `~/.config/vermilion/words.txt`, and the personal list that Enchant keeps for every program count as spelt right.
- The manual's topic Spell checking, which also says how to install the dictionary of another language.
### Changed
- The light editor is now a beta: its planned features for 0.1.x are complete, and the releases from 0.1.1 to 0.1.7 brought fixes and hardening.
- Vermilion needs Enchant 2 (`libenchant-2-2`), and the package recommends `hunspell-en-us`, the US English dictionary.
- A file inside an open LUKS2 disk image, an encrypted container kept in a file, no longer opens in a tab: it is handed to Vermilion IDE, or refused with the reason when the IDE is missing or does not take it, and Save As and `--diff` refuse it too.

## 0.1.7 (2026-12-15)
### Fixed
- A file with a part that is invalid in UTF-16 or Windows-1252, such as half of a surrogate pair, opens read-only with that part shown as escapes, as invalid UTF-8 already did, instead of not opening at all.
- File > Open no longer freezes the window when a network share does not answer.
- Crash recovery refuses a link in the place of its own two folders, so the copies of unsaved text cannot be redirected elsewhere.
- The package changes and removes only its own entry in apt's list of sources, whatever else the file holds, and never takes another PPA for its own.
- A file whose date lies impossibly far away, as an archive can give it, no longer overflows the editor's arithmetic.

## 0.1.6 (2026-12-13)
### Fixed
- A file name holding terminal control codes no longer changes the terminal it is named in: the messages of the command line show such characters as codes, for example `\u001b`.
- A start reopens at most 50 tabs, the one that was active always among them, and the status bar counts the files left closed.
- `settings.ini` and `state.ini` are read only when they are ordinary files of 256 KiB at most: a larger one is set aside as damaged, and a pipe, a device or a folder in their place no longer stalls the start.

## 0.1.5 (2026-12-12)
### Fixed
- A file rewritten between the editor's reads of it is now noticed: opening, reloading and Encoding > Reopen as read the file once and show exactly the bytes they checked, and a save reads the file back and compares it with the saved text.
- Encoding > Reopen as no longer hangs a tab when a named pipe or a device has taken the file's place: the file is checked as an open checks it, and refused at once.
- A device given as a file is refused before it is opened.
- The package pins its PPA whenever a source lists it, also one added with `add-apt-repository`, and never replaces a pin file of your own.
- A regular-expression search too costly to finish now says "Search stopped: the pattern is too costly here" instead of reporting no match, in the editor and in the Help window.
### Added
- File > Reload from Disk, the Reload of the bar shown for a changed file, and Encoding > Reopen as ask before reading a file over the large-file limit, as opening it does.
### Changed
- The manual says how a file named `--help`, `--version` or `--gapplication-service` among the names a wildcard gives acts as an option, and how to avoid it.

## 0.1.4 (2026-12-11)
### Fixed
- A file changed on purpose so that it keeps its old hash is now noticed: the file hash is SipHash-2-4, with a secret key made at every start, in place of `vh64`.
- A named pipe, a device or a folder opened as a file no longer hangs the editor: File > Open refuses them at once, and the editor reads only regular files, no further than their size.
- Closing a tab or quitting no longer waits on a file that cannot be read: after 5 seconds the usual question is asked.
- The PPA that the package adds now serves only `vermilion`: an apt pin gives every other package from it the lowest priority.
### Added
- A question before opening a file over the large-file limit, 100 MB unless changed in Settings, Files tab.
### Changed
- The manual's crash-recovery topic says that recovery copies are not encrypted.

## 0.1.3 (2026-12-10)
### Fixed
- `--make-default` and `--revert-default` keep the rest of `~/.config/mimeapps.list` as it was: its permissions, its comments, other programs' settings and, when the file is a link, the link.
- `--make-default` changes nothing when `mimeapps.list` cannot be read as a list of default programs.
- A recovery copy larger than any the editor writes, about 400 MB, is no longer read.
### Added
- Search keywords in the menu entry, so a menu search for "code" or "plain text" finds the editor.
- `debian/watch`, so `uscan` finds new releases.

## 0.1.2 (2026-12-09)
### Fixed
- `vermilion *` no longer changes your default programs when the folder holds a file named `--make-default` or `--revert-default`: the two options count only as the sole argument.
- `--` ends the options: every argument after it is a file name, with `--diff` too.
- Reopening a changed document in another encoding now says that only Discard Changes and Reopen loses your unsaved changes.
### Changed
- About, the manual page and the package link to the public repository again.

## 0.1.1 (2026-12-08)
### Changed
- About, the manual page and the package linked to a new repository address, which is no longer public; the next release links here again.
- The contributor documents moved into `docs/`.

## 0.1.0 (2026-12-08)
### Added
- vermilion: first release of the light editor, the same program as 0.1.0~rc2.
- A `.tar.gz` that installs the editor without the PPA, with `install.sh` and its `--uninstall`.
- Releases on GitHub, with checksums, a signature and build attestations.
### Changed
- The source tarball leaves out the coding agent's settings and a writing aid used for the docs.

## 0.1.0~rc2 (2026-12-07)
### Added
- vermilion: the package asks whether to keep Vermilion updated through its PPA.
### Fixed
- Fixed a test bug that broke some package builds.

## 0.1.0~rc1 (2026-12-06)
### Added
- vermilion: first release candidate of the light editor.
- Tabs, syntax colours, auto-indent and bracket matching.
- Find, Replace with regular expressions, and Go to Line.
- Encodings and line endings kept as found.
- Reload or warn when a file changes on disk.
- Compare with Disk, and `vermilion --diff`.
- Crash recovery of unsaved text.
- Open Recent, and the last tabs reopened at start.
- Settings: colour mode, font, tab width, start size.
- The manual in Help (F1).
- `--make-default` and `--revert-default`.
- Packages for Ubuntu 24.04, 26.04 and 26.10 through the PPA.
