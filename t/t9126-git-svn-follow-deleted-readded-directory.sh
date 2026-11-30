#!/bin/sh
# rgit-conformance: copied unchanged from git v2.56.1, path t/t9126-git-svn-follow-deleted-readded-directory.sh
# (https://github.com/git/git/blob/v2.56.1/t/t9126-git-svn-follow-deleted-readded-directory.sh). GPL-2.0, see LICENSE.
#
# Copyright (c) 2008 Alec Berryman

test_description='git svn fetch repository with deleted and readded directory'

. ./lib-git-svn.sh

# Don't run this by default; it opens up a port.
require_svnserve

test_expect_success 'load repository' '
    svnadmin load -q "$rawsvnrepo" < "$TEST_DIRECTORY"/t9126/follow-deleted-readded.dump
    '

test_expect_success 'fetch repository' '
    start_svnserve &&
    git svn init svn://127.0.0.1:$SVNSERVE_PORT &&
    git svn fetch
    '

test_done
