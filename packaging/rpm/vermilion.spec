# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
# The package of Vermilion Editor for Fedora and RHEL 10 (Copr) and openSUSE (the Open Build
# Service), one recipe for all. tools/package_sources.sh fills in what stands between two @.

Name:           vermilion
Version:        @VERSION@
Release:        1%{?dist}
Summary:        Light, fast text and code editor
License:        GPL-3.0-or-later AND LGPL-2.1-or-later AND LGPL-2.0-or-later AND FSFAP
URL:            https://www.vermilioneditor.org/
Source0:        https://github.com/adamjeremy-sk/Vermilion-Editor/releases/download/v@NAMED@/vermilion-@NAMED@-source.tar.gz

BuildRequires:  cmake >= 3.28
BuildRequires:  gcc-c++
BuildRequires:  pkgconfig(enchant-2)
BuildRequires:  pkgconfig(libpcre2-8)
BuildRequires:  pkgconfig(gtest)
BuildRequires:  pkgconfig(gtk4) >= 4.10
BuildRequires:  desktop-file-utils
%if 0%{?suse_version}
BuildRequires:  AppStream
BuildRequires:  gettext-tools
BuildRequires:  hicolor-icon-theme
BuildRequires:  myspell-en_US
BuildRequires:  enchant-2-backend-hunspell
BuildRequires:  rsvg-convert
Recommends:     myspell-en_US
Requires:       enchant-2-backend-hunspell
%else
BuildRequires:  appstream
BuildRequires:  gettext
BuildRequires:  hunspell-en-US
BuildRequires:  librsvg2-tools
Recommends:     hunspell-en-US
%endif
Requires:       hicolor-icon-theme

%description
Vermilion Editor is a light, fast text and code editor for Linux, with syntax
colours for many languages and a menu bar where every command has its place.

It offers back unsaved text after a crash, reads every file again after a save,
and shows both versions side by side when something else has changed your file,
so that you choose what stays. It checks spelling, prints with a preview, keeps
encodings and line endings as it finds them, speaks seven languages and carries
its manual with it (F1).

%prep
%autosetup -n vermilion-@NAMED@

%build
%cmake -DVERMILION_WARNINGS_AS_ERRORS=OFF
%cmake_build

%install
%cmake_install
%find_lang vermilion

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/io.github.adamjeremy_sk.Vermilion.desktop
%ctest

%files -f vermilion.lang
%license LICENSE LICENSES/FSFAP.txt LICENSES/LGPL-2.1-or-later.txt LICENSES/LGPL-2.0-or-later.txt
%doc README.md docs/CHANGELOG.md
%{_bindir}/vermilion
%{_datadir}/applications/io.github.adamjeremy_sk.Vermilion.desktop
%{_datadir}/metainfo/io.github.adamjeremy_sk.Vermilion.metainfo.xml
%{_datadir}/icons/hicolor/*/apps/io.github.adamjeremy_sk.Vermilion.png
%{_mandir}/man1/vermilion.1*

%changelog
* @RPMDATE@ Adam Hainstock <adamhainstock@tutamail.com> - @VERSION@-1
- Vermilion Editor @VERSION@. What is new: docs/CHANGELOG.md.
