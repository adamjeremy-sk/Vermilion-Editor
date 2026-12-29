# Installing and updating
Vermilion Editor is built for Ubuntu 24.04, 26.04 and 26.10 on 64-bit PCs (x86-64), and three installation methods
exist there: its PPA, a `.deb` file, or a `.tar.gz` folder in your home folder, of which only the PPA, which the `.deb`
file offers to add, delivers new versions automatically together with the rest of the system. Debian 13, Fedora 44 and
45, RHEL 10, openSUSE Leap 16 and openSUSE Tumbleweed have repositories of their own, described below.

In the file names on this page, VERSION stands for the number of a release: write that of the newest one instead.

## From the PPA
The PPA `ppa:adamjeremy-sk/vermilion` publishes every version for each of these releases, so that apt installs new
versions automatically alongside your other updates once these two commands have added the repository and installed
the package:
- `sudo add-apt-repository ppa:adamjeremy-sk/vermilion`
- `sudo apt install vermilion`

## From a .deb file on Ubuntu
Every release on the project's GitHub page, `github.com/adamjeremy-sk/Vermilion-Editor`, offers a file named like
`vermilion-VERSION-amd64.deb`, which `sudo apt install ./vermilion-VERSION-amd64.deb` installs on each of these releases,
together with every library it needs. During the installation the package asks "Keep Vermilion updated via apt through
its PPA?": Yes, the default, adds the PPA and its signing key, trusted exclusively for this repository, whereas No adds
nothing, and `sudo dpkg-reconfigure vermilion` repeats the question later. When the PPA is already among your software
sources, or on a release that the PPA does not build for, the package asks nothing and adds no source. The same holds
for an entry of yours that is switched off with `Enabled: no`: the package leaves it so, and names its file, where you
can switch it on. One in a comment does not count.

An upgrade of the package leaves the entry as you have changed it, and one that you removed stays removed. An upgrade of
Ubuntu switches every PPA off; when the package is next upgraded or installed again, it writes its entry for the new
release, unless you had put the old one in a comment. On a release that the PPA does not build for, the entry stays,
switched off.

Whenever the PPA is listed, whether you or the package added it, the package also writes an apt preference,
`/etc/apt/preferences.d/adamjeremy-sk-ubuntu-vermilion.pref`. With it, apt takes only `vermilion` from this repository
and never replaces another package with one from it. The preference stays until you answer No or purge the package.

## On Debian, Fedora, RHEL and openSUSE
Each of these systems has a repository that delivers every version since 0.9.2 together with your other updates. Copr,
the build service of the Fedora project, holds the one for Fedora and RHEL, and openSUSE's Open Build Service holds the
others.

On Debian 13, the first command fetches the key of the repository and the second adds the repository itself:
- `sudo wget -O /etc/apt/keyrings/vermilion.asc https://download.opensuse.org/repositories/home:/adamjeremy-sk:/vermilion/Debian_13/Release.key`
- `echo "deb [signed-by=/etc/apt/keyrings/vermilion.asc] https://download.opensuse.org/repositories/home:/adamjeremy-sk:/vermilion/Debian_13/ ./" | sudo tee /etc/apt/sources.list.d/vermilion.list`
- `sudo apt update`
- `sudo apt install vermilion`

On Fedora 44 and 45, two commands are enough, whereas RHEL 10 and Rocky Linux 10 need
`sudo dnf install dnf-plugins-core` before them:
- `sudo dnf copr enable adamjeremy-sk/vermilion`
- `sudo dnf install vermilion`

On openSUSE Leap 16:
- `sudo zypper addrepo https://download.opensuse.org/repositories/home:/adamjeremy-sk:/vermilion/openSUSE_Leap_16.0/home:adamjeremy-sk:vermilion.repo`
- `sudo zypper install vermilion`

On openSUSE Tumbleweed:
- `sudo zypper addrepo https://download.opensuse.org/repositories/home:/adamjeremy-sk:/vermilion/openSUSE_Tumbleweed/home:adamjeremy-sk:vermilion.repo`
- `sudo zypper install vermilion`

During the first installation, dnf and zypper display the key that signs the packages and ask whether you trust it. The
fingerprint is `28D429B9B2CC25DE1416C05833AB28004F7BBD27` on Fedora and RHEL, and
`2BF8E475DC705168FFF174F52768318B4C4DB4FA` on openSUSE.

## One package without a repository
Since version 0.9.1, every release also offers its packages as files on the project's GitHub page, except for
Tumbleweed, whose libraries change too often for a file that nobody builds again. A file adds no repository, so a newer
version is installed the same way, over the previous one. `wget` downloads it, for example
`wget https://github.com/adamjeremy-sk/Vermilion-Editor/releases/download/vVERSION/vermilion-VERSION-debian13-amd64.deb`, and
in the same folder one of these commands installs it together with every library
it needs:
- Debian 13: `sudo apt install ./vermilion-VERSION-debian13-amd64.deb`
- Fedora 45: `sudo dnf install ./vermilion-VERSION-fedora45-x86_64.rpm`, or the file named `fedora44`
- RHEL 10 and Rocky Linux 10: `sudo dnf install ./vermilion-VERSION-rhel10-x86_64.rpm`
- openSUSE Leap 16: `sudo zypper install --allow-unsigned-rpm ./vermilion-VERSION-opensuse-leap16-x86_64.rpm`

These files carry no signature of their own, which is why zypper requires that additional option, whereas the signed
checksums described under Checking a download confirm that a file is genuine.

## From the .tar.gz folder
The file named like `vermilion-VERSION-linux-x86_64.tar.gz` contains the program with its menu entry, icons and manual
page, and its installation script copies everything into your home folder without requiring a password:
- `tar -xzf vermilion-VERSION-linux-x86_64.tar.gz`
- `vermilion-VERSION/install.sh`

The script first verifies that the program actually runs on your system, and when it cannot, it names what is missing,
such as a library together with the name of its package on Ubuntu, and installs nothing. Otherwise it copies the files into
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
remove vermilion` removes it. The repository stays until you remove it too: with
`sudo rm /etc/apt/sources.list.d/vermilion.list /etc/apt/keyrings/vermilion.asc` on Debian, with
`sudo dnf copr remove adamjeremy-sk/vermilion` on Fedora and RHEL, and with
`sudo zypper removerepo home_adamjeremy-sk_vermilion` on openSUSE.

On every system, `~/.local/share/vermilion/install.sh --uninstall` removes a `.tar.gz` installation after restoring
your default programs exactly as `vermilion --revert-default` does, together with the folders that are empty then; it
finds an installation that went to another `$XDG_DATA_HOME` by its own place. Your settings in `~/.config/vermilion` remain in
every case.

## Checking a download
Every release also offers `SHA256SUMS`, Adam Hainstock's signature of it in `SHA256SUMS.asc`, and GitHub's attestation
that the project's own workflows built each file, and the notes of each release give the commands that verify them.
