# SPDX-License-Identifier: GPL-2.0-only
#
# Test image for the legacy-command scripts (git-svn t91xx, cvs t92xx/t94xx/
# t96xx, gitweb t95xx, perl t9700, git-p4 t98xx, completion t990x) and the
# locale/perl prerequisites of other scripts. Based on the Arch image the
# lib-httpd.sh scripts run in (Apache); with BASE=rgit-httpd-test the first
# step is a no-op. The Ubuntu CI runners install the same tools with
# ci/install-legacy-tools.sh; keep the two in step.
#
#   docker build -f ci/legacy-test.Dockerfile -t rgit-legacy-test .
#   docker run --rm --user "$(id -u):$(id -g)" -v "$PWD:$PWD" -w "$PWD" \
#       -v /etc/passwd:/etc/passwd:ro -v /etc/group:/etc/group:ro \
#       --tmpfs "/run/user/$(id -u):uid=$(id -u),gid=$(id -g),mode=700" \
#       rgit-legacy-test ./run --mode both --rgit ... t9100 ...
#
# Mount the conformance checkout, the rgit binary and the reference build
# (~/.cache/rgit-conformance) at identical paths; run as a non-root user
# (Apache and the cvs scripts refuse root). Also mount /etc/passwd and
# /etc/group read-only so the uid has a name (cvs, t1304 `id -u -n`), and
# give the uid a /run/user directory: without it gpg-agent puts its socket
# under the long trash path, which is too long, and the GPG prerequisite
# fails. GIT_TEST_SVNSERVE=1 enables the svnserve scripts (t9113, t9126).
ARG BASE=archlinux:base
FROM ${BASE}

# Same packages as the httpd test image.
RUN pacman -Syu --noconfirm --needed apache perl python which diffutils \
	procps-ng gettext openssl zlib curl expat pcre2 \
 && pacman -Scc --noconfirm

# subversion ships the perl SVN:: bindings git-svn needs; perl modules for git-svn
# (Term::ReadKey), cvsserver (DBI, DBD::SQLite), gitweb (CGI), t0019 (JSON);
# glibc-locales provides is_IS.UTF-8/is_IS.ISO-8859-1 for the gettext
# scripts; time for USR_BIN_TIME; bash-completion for t9902/t9903; gnupg
# for the GPG prerequisite (t3435, t5573, ...).
RUN pacman -S --noconfirm --needed subversion perl-term-readkey perl-dbi \
	perl-dbd-sqlite perl-cgi perl-json perl-io-tty bash-completion \
	glibc-locales time libarchive gnupg libbsd libxcrypt-compat krb5 \
 && pacman -Scc --noconfirm

# cvs 1.12 for cvsexportcommit/cvsserver/cvsimport: Arch only has 1.11,
# whose `cvs version` needs a CVSROOT (the scripts' probe) and which lacks
# :fork:. cvsimport needs cvsps 2.x (3.x dropped the interface
# git-cvsimport uses); Arch has none. Both are taken from Debian's amd64
# builds (single binaries; libbsd, libxcrypt-compat, krb5, zlib above).
ARG CVS_DEB=http://deb.debian.org/debian/pool/main/c/cvs/cvs_1.12.13+real-31_amd64.deb
ARG CVSPS_DEB=http://deb.debian.org/debian/pool/main/c/cvsps/cvsps_2.1-10_amd64.deb
# git-lfs as a release binary (the Arch package would pull in a system git).
ARG LFS_VERSION=3.6.1
# Perforce Helix Core p4/p4d (free download), the version git's own CI uses.
ARG P4WHENCE=https://cdist2.perforce.com/perforce/r23.2/bin.linux26x86_64
RUN set -e; cd /tmp \
 && curl -fsSL -o cvsps.deb "$CVSPS_DEB" \
 && bsdtar -xf cvsps.deb data.tar.xz \
 && bsdtar -xf data.tar.xz ./usr/bin/cvsps \
 && install -m 755 usr/bin/cvsps /usr/local/bin/cvsps \
 && curl -fsSL -o cvs.deb "$CVS_DEB" \
 && bsdtar -xf cvs.deb data.tar.gz \
 && bsdtar -xf data.tar.gz ./usr/bin/cvs \
 && install -m 755 usr/bin/cvs /usr/local/bin/cvs \
 && curl -fsSL -o lfs.tgz "https://github.com/git-lfs/git-lfs/releases/download/v$LFS_VERSION/git-lfs-linux-amd64-v$LFS_VERSION.tar.gz" \
 && bsdtar -xf lfs.tgz \
 && install -m 755 "git-lfs-$LFS_VERSION/git-lfs" /usr/local/bin/git-lfs \
 && curl -fsSL -o /usr/local/bin/p4 "$P4WHENCE/p4" \
 && curl -fsSL -o /usr/local/bin/p4d "$P4WHENCE/p4d" \
 && chmod 755 /usr/local/bin/p4 /usr/local/bin/p4d \
 && rm -rf /tmp/* \
 && cvs --version | grep -F 1.12 && cvsps -h 2>&1 | head -n 1 && p4 -V | tail -n 2 && p4d -V | tail -n 2 \
 && perl -MSVN::Core -e 'print "SVN::Core $SVN::Core::VERSION\n"' \
 && locale -a | grep -i '^is_is'

ENV LANG=C.UTF-8
CMD ["/usr/bin/bash"]
