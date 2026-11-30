#!/bin/sh
# rgit-conformance: copied unchanged from git v2.56.1, path t/t0202-gettext-perl.sh
# (https://github.com/git/git/blob/v2.56.1/t/t0202-gettext-perl.sh). GPL-2.0, see LICENSE.
#
# Copyright (c) 2010 Ævar Arnfjörð Bjarmason
#

test_description='Perl gettext interface (Git::I18N)'

. ./lib-gettext.sh
. "$TEST_DIRECTORY"/lib-perl.sh
skip_all_if_no_Test_More

test_expect_success 'run t0202/test.pl to test Git::I18N.pm' '
	"$PERL_PATH" "$TEST_DIRECTORY"/t0202/test.pl 2>stderr &&
	test_must_be_empty stderr
'

test_done
