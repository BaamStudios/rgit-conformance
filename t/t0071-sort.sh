#!/bin/sh
# rgit-conformance: copied unchanged from git v2.56.1, path t/t0071-sort.sh
# (https://github.com/git/git/blob/v2.56.1/t/t0071-sort.sh). GPL-2.0, see LICENSE.

test_description='verify sort functions'

. ./test-lib.sh

test_expect_success 'DEFINE_LIST_SORT_DEBUG' '
	test-tool mergesort test
'

test_done
