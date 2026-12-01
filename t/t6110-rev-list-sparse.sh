#!/bin/sh
# rgit-conformance: copied unchanged from git v2.56.1, path t/t6110-rev-list-sparse.sh
# (https://github.com/git/git/blob/v2.56.1/t/t6110-rev-list-sparse.sh). GPL-2.0, see LICENSE.

test_description='operations that cull histories in unusual ways'
GIT_TEST_DEFAULT_INITIAL_BRANCH_NAME=main
export GIT_TEST_DEFAULT_INITIAL_BRANCH_NAME

. ./test-lib.sh

test_expect_success setup '
	test_commit A &&
	test_commit B &&
	test_commit C &&
	git checkout -b side HEAD^ &&
	test_commit D &&
	test_commit E &&
	git merge main
'

test_expect_success 'rev-list --first-parent --boundary' '
	git rev-list --first-parent --boundary HEAD^..
'

test_done
