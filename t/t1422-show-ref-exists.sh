#!/bin/sh
# rgit-conformance: copied unchanged from git v2.56.1, path t/t1422-show-ref-exists.sh
# (https://github.com/git/git/blob/v2.56.1/t/t1422-show-ref-exists.sh). GPL-2.0, see LICENSE.

test_description='show-ref --exists'
GIT_TEST_DEFAULT_INITIAL_BRANCH_NAME=main
export GIT_TEST_DEFAULT_INITIAL_BRANCH_NAME

. ./test-lib.sh

. "$TEST_DIRECTORY"/show-ref-exists-tests.sh
