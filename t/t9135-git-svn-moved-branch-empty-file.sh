#!/bin/sh
# rgit-conformance: copied unchanged from git v2.56.1, path t/t9135-git-svn-moved-branch-empty-file.sh
# (https://github.com/git/git/blob/v2.56.1/t/t9135-git-svn-moved-branch-empty-file.sh). GPL-2.0, see LICENSE.

test_description='test moved svn branch with missing empty files'

. ./lib-git-svn.sh
test_expect_success 'load svn dumpfile'  '
	svnadmin load "$rawsvnrepo" < "${TEST_DIRECTORY}/t9135/svn.dump"
	'

test_expect_success 'clone using git svn' 'git svn clone -s "$svnrepo" x'

test_expect_success 'test that b1 exists and is empty' '
	(
		cd x &&
		git reset --hard origin/branch-c &&
		test_must_be_empty b1
	)
	'

test_done
