#!/bin/sh
# rgit-conformance: copied unchanged from git v2.56.1, path t/t9136-git-svn-recreated-branch-empty-file.sh
# (https://github.com/git/git/blob/v2.56.1/t/t9136-git-svn-recreated-branch-empty-file.sh). GPL-2.0, see LICENSE.

test_description='test recreated svn branch with empty files'

. ./lib-git-svn.sh
test_expect_success 'load svn dumpfile'  '
	svnadmin load "$rawsvnrepo" < "${TEST_DIRECTORY}/t9136/svn.dump"
	'

test_expect_success 'clone using git svn' 'git svn clone -s "$svnrepo" x'

test_done
