#!/bin/sh
# rgit-conformance: copied unchanged from git v2.56.1, path t/t9150-svk-mergetickets.sh
# (https://github.com/git/git/blob/v2.56.1/t/t9150-svk-mergetickets.sh). GPL-2.0, see LICENSE.
#
# Copyright (c) 2007 Sam Vilain
#

test_description='git-svn svk merge tickets'

. ./lib-git-svn.sh

test_expect_success 'load svk depot' "
	svnadmin load -q '$rawsvnrepo' \
	  < '$TEST_DIRECTORY/t9150/svk-merge.dump' &&
	git svn init --minimize-url -R svkmerge \
	  --rewrite-root=http://svn.example.org \
	  -T trunk -b branches '$svnrepo' &&
	git svn fetch --all
	"

uuid=b48289b2-9c08-4d72-af37-0358a40b9c15

test_expect_success 'svk merges were represented coming in' "
	[ $(git cat-file commit HEAD | grep parent | wc -l) -eq 2 ]
	"

test_done
