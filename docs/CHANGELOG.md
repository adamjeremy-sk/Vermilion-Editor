<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk) -->
# Changelog
`vermilion`, `vermilion-ide` and `ctxmon` share one version. Newest first.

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
