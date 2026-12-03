#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
#
# Self-test of the native fallback wrapper (fallback-git/fallback-git.c): for
# many calls it must route to the same program with the same arguments and
# write the same TAP lines as the bash wrapper that ./run generates. The calls
# are a fixed list plus, for every line of implemented.txt, an argument list
# that fits the line, one with an extra argument and one without the last.
# Needs a C compiler. On Windows only the native wrapper exists (nothing to
# compare); there the self-test just builds it and routes a few calls.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

mkdir -p "$tmp/ref"
cat >"$tmp/rgit" <<'EOS'
#!/bin/sh
echo "rgit[$0] $*"
EOS
for p in git git-upload-pack scalar git-svn; do
	cat >"$tmp/ref/$p" <<'EOS'
#!/bin/sh
echo "ref[${0##*/}] $* GIT_EXEC_PATH=$GIT_EXEC_PATH"
EOS
done
chmod +x "$tmp/rgit" "$tmp"/ref/*

# Extract the two install functions from ./run and build both wrappers.
export RGIT_BIN=$tmp/rgit REF_BUILD=$tmp/ref IMPLEMENTED=$ROOT/implemented.txt ROOT
DASHED="git-upload-pack" LEGACY="git-svn" ON_WINDOWS=
die() { echo "$*" >&2; exit 1; }
link_prog() { ln -s "$1" "$2"; }
eval "$(sed -n '/^make_fallback_native_install() {/,/^}/p; /^make_fallback_install() {/,/^}/p' "$ROOT/run")"
RGIT_FALLBACK_NATIVE= make_fallback_install "$tmp/bash"
make_fallback_native_install "$tmp/native"
sed -i "s|^RGIT=.*|RGIT=$tmp/rgit|" "$tmp/native/.fallback-git.conf"

calls="$tmp/calls"
{
	printf '%s\n' \
		"git --version" "git -v" "git --help" "git -h" "git" "git --exec-path" "git --exec-path=x" \
		"git -C x status" "git -c a=b status -s" "git -C x -c a=b --git-dir d init" "git --list-cmds=main" \
		"git --list-cmds foo init" "git --bare init" "git status" "git add -A" "git foo bar" "git -p log" \
		"git-upload-pack x" "git-upload-pack --stateless-rpc x" "git-svn rebase" "scalar clone x" \
		"git diff --cached" "git diff -- a b" "git log --oneline -3" "git log -S" "git log -Sfoo --stat" \
		"git commit -am msg" "git commit -m x --amend" "git clone -q a b" "git clone --depth=1 a b" \
		"git fetch -q origin" "git fetch http://x" "git fetch git://x" "git pull -r" "git pull --rebase=true" \
		"git pull --rebase=false" "git merge -s ours x" "git merge -sresolve x" "git merge -sfoo x" \
		"git rev-list --abbrev=7 HEAD" "git rev-list --abbrev=x HEAD" "git show-ref --verify" \
		"git bisect visualize" "git bisect start" "git bisect view" "git bisect" "git tag -s x" "git tag -l"
	sed -e 's/#.*//' "$ROOT/implemented.txt" | awk 'NF { print }' | while read -r line
	do
		# one argument that fits each token: first alternative of @( ), a plain
		# word for !( ) and ?( ) * + groups, "x" for * and "y" for ?
		fit=$(printf '%s\n' "$line" | sed -E '
			:a
			s/@\(([^|()]*)[^()]*\)/\1/
			s/[!?*+]\([^()]*\)/w/
			ta
			s/\.\.\.//g
			s/\*/x/g
			s/\?/y/g')
		printf 'git %s\n' "$fit"
		printf 'git %s zz\n' "$fit"
		printf 'git %s\n' "${fit% *}"
		printf 'git-%s\n' "$fit"
	done
} >"$calls"

fail=0 n=0
while read -r -a c
do
	n=$((n + 1))
	name=${c[0]}
	out=()
	for w in bash native
	do
		: >"$tmp/tap-$w"
		env -u GIT_EXEC_PATH RGIT_CONFORMANCE_TAP="$tmp/tap-$w" "$tmp/$w/$name" "${c[@]:1}" >"$tmp/out-$w" 2>&1 || true
		sed -i "s|$tmp/$w/|INST/|g; s|$tmp/native/|INST/|g" "$tmp/out-$w"
		cat "$tmp/tap-$w" >>"$tmp/out-$w"
	done
	if ! cmp -s "$tmp/out-bash" "$tmp/out-native"
	then
		echo "differs: ${c[*]}" >&2
		diff "$tmp/out-bash" "$tmp/out-native" >&2 || true
		fail=1
	fi
	grep -q "^rgit" "$tmp/out-bash" && routed=$((${routed:-0} + 1))
done <"$calls"
echo "fallback wrapper self-test: $n calls compared, ${routed:-0} routed to rgit"
exit $fail
