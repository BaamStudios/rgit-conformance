#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
#
# Installs what the legacy-command scripts need on an Ubuntu runner (GitHub
# Actions ubuntu-latest), so they run instead of skipping: git-svn t91xx,
# cvs t92xx/t94xx/t96xx, gitweb t95xx, perl t9700, git-p4 t98xx, completion
# t990x, plus the locale/perl prerequisites of other scripts. The Ubuntu
# counterpart of ci/legacy-test.Dockerfile (Arch, for local runs).
#
#   ci/install-legacy-tools.sh [DOWNLOAD_DIR]
#
# DOWNLOAD_DIR (default ~/.cache/rgit-legacy-tools) keeps the downloaded
# binaries (Perforce p4/p4d, git-lfs, cvsps if needed); the workflows cache
# it with actions/cache, keyed on this file. Runs apt-get through sudo
# unless it runs as root. Installs the downloaded programs to /usr/local/bin.
set -eu

DL=${1:-${HOME}/.cache/rgit-legacy-tools}
SUDO=
test "$(id -u)" = 0 || SUDO=sudo

# Perforce Helix Core p4/p4d (free download), the version git's own CI uses.
P4_RELEASE=r23.2
P4WHENCE=https://cdist2.perforce.com/perforce/$P4_RELEASE/bin.linux26x86_64
# git-lfs as a release binary (the Ubuntu package depends on a system git).
LFS_VERSION=3.6.1
# cvsimport needs cvsps 2.x (3.x dropped the interface git-cvsimport uses).
CVSPS_DEB=http://deb.debian.org/debian/pool/main/c/cvsps/cvsps_2.1-10_amd64.deb

# subversion + libsvn-perl: svn, svnadmin, svnserve and the SVN:: bindings of
# git-svn; perl modules for git-svn (Term::ReadKey), cvsserver (DBI,
# DBD::SQLite), gitweb (CGI), t0019 (JSON), IO::Pty (test_terminal); cvs is
# 1.12 on Ubuntu; locales for is_IS (lib-gettext.sh); time for
# USR_BIN_TIME; highlight for gitweb's highlight tests; bash-completion for
# t9902/t9903; python-is-python3 because the reference build's git-p4 starts
# with #!/usr/bin/python (git's default PYTHON_PATH).
$SUDO env DEBIAN_FRONTEND=noninteractive apt-get update -q
$SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y -q --no-install-recommends \
	subversion libsvn-perl cvs libdbd-sqlite3-perl libcgi-pm-perl libjson-perl \
	libterm-readkey-perl libio-pty-perl locales time highlight bash-completion \
	python-is-python3 ca-certificates curl

# Ubuntu 24.04 has cvsps 2.1; fall back to Debian's 2.1 should a
# runner image ever offer only 3.x.
case "$(apt-cache policy cvsps | sed -n 's/^ *Candidate: *//p')" in
2.*)
	$SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y -q --no-install-recommends cvsps
	;;
*)
	mkdir -p "$DL"
	test -s "$DL/cvsps.deb" || curl -fsSL -o "$DL/cvsps.deb" "$CVSPS_DEB"
	$SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y -q --no-install-recommends "$DL/cvsps.deb"
	;;
esac

# is_IS.UTF-8 and is_IS (ISO-8859-1): GETTEXT_LOCALE, GETTEXT_ISO_LOCALE.
$SUDO locale-gen is_IS.UTF-8 is_IS

mkdir -p "$DL/p4-$P4_RELEASE"
for p in p4 p4d
do
	test -s "$DL/p4-$P4_RELEASE/$p" ||
		curl -fsSL -o "$DL/p4-$P4_RELEASE/$p" "$P4WHENCE/$p"
	$SUDO install -m 755 "$DL/p4-$P4_RELEASE/$p" /usr/local/bin/$p
done

lfs=git-lfs-linux-amd64-v$LFS_VERSION.tar.gz
test -s "$DL/$lfs" ||
	curl -fsSL -o "$DL/$lfs" "https://github.com/git-lfs/git-lfs/releases/download/v$LFS_VERSION/$lfs"
tmp=$(mktemp -d)
tar -xzf "$DL/$lfs" -C "$tmp"
$SUDO install -m 755 "$tmp/git-lfs-$LFS_VERSION/git-lfs" /usr/local/bin/git-lfs
rm -rf "$tmp"

# What the scripts probe; any failure stops here instead of skipping later.
cvs --version | grep -F 1.12.
dpkg-query -W cvsps | grep '\s2\.'
svn --version --quiet
perl -MSVN::Core -e 'print "SVN::Core $SVN::Core::VERSION\n"'
perl -MDBD::SQLite -MCGI -MJSON -MTerm::ReadKey -MIO::Pty -e 'print "perl modules ok\n"'
p4 -V | tail -n 2
p4d -V | tail -n 2
git-lfs version
/usr/bin/python --version
highlight --version | head -n 2
locale -a | grep -i '^is_is'
locale -a | grep -qi '^is_is\.iso88591$'
locale -a | grep -qi '^is_is\.utf-\{0,1\}8$'
