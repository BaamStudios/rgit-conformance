#!/bin/sh
# rgit-conformance: copied unchanged from git v2.56.1, path t/t9121-git-svn-fetch-renamed-dir.sh
# (https://github.com/git/git/blob/v2.56.1/t/t9121-git-svn-fetch-renamed-dir.sh). GPL-2.0, see LICENSE.
#
# Copyright (c) 2008 Santhosh Kumar Mani


test_description='git svn can fetch renamed directories'

. ./lib-git-svn.sh

test_expect_success 'load repository with renamed directory' '
	svnadmin load -q "$rawsvnrepo" < "$TEST_DIRECTORY"/t9121/renamed-dir.dump
	'

test_expect_success 'init and fetch repository' '
	git svn init "$svnrepo/newname" &&
	git svn fetch
	'

test_done

