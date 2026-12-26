# Installing and updating
Vermilion Editor is built for Ubuntu 24.04, 26.04 and 26.10 on 64-bit PCs (x86-64), and three installation methods
exist there: its PPA, a `.deb` file, or a `.tar.gz` folder in your home folder, of which only the PPA, which the `.deb`
file offers to add, delivers new versions automatically together with the rest of the system. Debian 13, Fedora 44 and
45, RHEL 10 and openSUSE Leap 16 have packages of their own, described below.

## From the PPA
The PPA `ppa:adamjeremy-sk/vermilion` publishes every version for each of these releases, so that apt installs new
versions automatically alongside your other updates once these two commands have added the repository and installed
the package:
- `sudo add-apt-repository ppa:adamjeremy-sk/vermilion`
- `sudo apt install vermilion`

## From a .deb file on Ubuntu
Every release on the project's GitHub page, `github.com/adamjeremy-sk/Vermilion-Editor`, offers a file named like
`vermilion-0.1.3-amd64.deb`, which `sudo apt install ./vermilion-0.1.3-amd64.deb` installs on each of these releases,
together with every library it needs. During the installation the package asks "Keep Vermilion updated via apt through
its PPA?": Yes, the default, adds the PPA and its signing key, trusted exclusively for this repository, whereas No adds
nothing, and `sudo dpkg-reconfigure vermilion` repeats the question later. When the PPA is already among your software
sources, or on a release that the PPA does not build for, the package asks nothing and adds no source.

Whenever the PPA is listed, whether you or the package added it, the package also writes an apt preference,
`/etc/apt/preferences.d/adamjeremy-sk-ubuntu-vermilion.pref`. With it, apt takes only `vermilion` from this repository
and never replaces another package with one from it.

## On Debian, Fedora, RHEL and openSUSE Leap
Since version 0.9.1, every release also offers a package for each of these systems. These commands, in the folder that
contains the package, install it together with every library it needs:
- Debian 13: `sudo apt install ./vermilion-0.9.2-debian13-amd64.deb`
- Fedora 44 and 45: `sudo dnf install ./vermilion-0.9.2-fedora44-x86_64.rpm`, or the file named `fedora45`
- RHEL 10 and Rocky Linux 10: `sudo dnf install ./vermilion-0.9.2-rhel10-x86_64.rpm`
- openSUSE Leap 16: `sudo zypper install --allow-unsigned-rpm ./vermilion-0.9.2-opensuse-leap16-x86_64.rpm`

These packages add no repository, so a newer version is installed the same way, over the previous one, and because they
carry no signature of their own, zypper requires that additional option, whereas the signed checksums described under
Checking a download confirm that a file is genuine.

## From the .tar.gz folder
The file named like `vermilion-0.1.3-linux-x86_64.tar.gz` contains the program with its menu entry, icons and manual
page, and its installation script copies everything into your home folder without requiring a password:
- `tar -xzf vermilion-0.1.3-linux-x86_64.tar.gz`
- `vermilion-0.1.3/install.sh`

The script first verifies that the program actually runs on your system, and when it cannot, it names what is missing,
such as a library together with the package that provides it, and installs nothing. Otherwise it copies the files into
`~/.local`, refreshes the menu and the icons, and asks "Make Vermilion your default text editor? [y/N]", where Enter
means no and `install.sh --make-default` answers yes immediately (see [Command-line options](command-line-options.md)).
It also warns when the package `vermilion` is installed simultaneously, and when `~/.local/bin` is missing from your
PATH, which Ubuntu adds automatically at your next login; since this folder delivers no updates, a newer version is
installed the same way, over the previous one. When something of your own already stands where one of Vermilion's files
belongs, such as a script named `~/.local/bin/vermilion`, the script names it and installs nothing.

## Removing Vermilion
On Ubuntu, `sudo apt remove vermilion` removes the package, and `sudo apt purge vermilion` additionally removes the PPA
entry and the apt preference that the package created, though not an entry that `add-apt-repository` wrote. On the
other systems with a package of their own, `sudo apt remove vermilion`, `sudo dnf remove vermilion` or `sudo zypper
remove vermilion` removes it.

On every system, `~/.local/share/vermilion/install.sh --uninstall` removes a `.tar.gz` installation after restoring
your default programs exactly as `vermilion --revert-default` does. Your settings in `~/.config/vermilion` remain in
every case.

## Checking a download
Every release also offers `SHA256SUMS`, Adam Hainstock's signature of it in `SHA256SUMS.asc`, and GitHub's attestation
that the project's own workflows built each file, and the notes of each release give the commands that verify them.
