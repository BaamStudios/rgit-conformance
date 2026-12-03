/* SPDX-License-Identifier: GPL-2.0-only
 *
 * Native fallback-mode `git` wrapper for ./run on Windows (rgit #684).
 *
 * It does exactly what the bash wrapper that run writes on Linux does (see
 * make_fallback_install in ./run): find the subcommand of the call, look it up
 * in implemented.txt, run rgit when a line matches and the reference program
 * otherwise, and log the decision to $RGIT_CONFORMANCE_TAP. The bash script
 * cannot be used on Windows: test-lib wants a native git.exe, and native
 * programs (rgit) cannot start a script as `git`.
 *
 * Installed as git.exe and, as hard links, under the other program names
 * (git-upload-pack.exe, scalar.exe, ...); the name it was started by is the
 * program name. Settings come from `.fallback-git.conf` next to the program:
 *
 *   RGIT=<rgit binary>   REF=<reference build directory>
 *   IMPLEMENTED=<implemented.txt>   SH=<POSIX shell for scripts in REF>
 *
 * Build:  gcc -O2 -o git.exe fallback-git.c -lshell32     (MSYS2 mingw64)
 * It also builds on Linux (cc -o git fallback-git.c), where `run` keeps using
 * the bash wrapper; selftest/fallback-wrapper.sh checks both against each
 * other.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/wait.h>
#endif

static void die(const char *msg)
{
	fprintf(stderr, "fallback-git: %s\n", msg);
	exit(127);
}

static void *xmalloc(size_t n)
{
	void *p = malloc(n ? n : 1);
	if (!p)
		die("out of memory");
	return p;
}

static char *xstrdup(const char *s)
{
	char *p = xmalloc(strlen(s) + 1);
	strcpy(p, s);
	return p;
}

/* ------------------------------------------------------------------ glob
 * bash `[[ str == pattern ]]` with extglob: * ? [...] \c and the groups
 * ?(a|b) *(a|b) +(a|b) @(a|b) !(a|b). pat/plen and str/slen are the whole
 * pattern and the whole subject. */

static int gmatch(const char *p, size_t pl, const char *s, size_t sl);

/* End of the group whose "(" is at p[open]: index of its ")" or pl. */
static size_t group_end(const char *p, size_t pl, size_t open)
{
	size_t i = open + 1;
	int depth = 1;

	while (i < pl) {
		if (p[i] == '\\' && i + 1 < pl) {
			i += 2;
			continue;
		}
		if (p[i] == '[') {
			size_t j = i + 1;
			if (j < pl && (p[j] == '!' || p[j] == '^'))
				j++;
			if (j < pl && p[j] == ']')
				j++;
			while (j < pl && p[j] != ']') {
				if (p[j] == '[' && j + 1 < pl && p[j + 1] == ':') {
					size_t k = j + 2;
					while (k + 1 < pl && !(p[k] == ':' && p[k + 1] == ']'))
						k++;
					if (k + 1 < pl) {
						j = k + 2;
						continue;
					}
				}
				j++;
			}
			if (j < pl) {
				i = j + 1;
				continue;
			}
		} else if (p[i] == '(') {
			depth++;
		} else if (p[i] == ')') {
			if (--depth == 0)
				return i;
		}
		i++;
	}
	return pl;
}

/* Next top-level "|" of an alternative list in p[from..to), or to. */
static size_t alt_end(const char *p, size_t from, size_t to)
{
	size_t i = from;
	int depth = 0;

	while (i < to) {
		if (p[i] == '\\' && i + 1 < to) {
			i += 2;
			continue;
		}
		if (p[i] == '[') {
			size_t j = i + 1;
			if (j < to && (p[j] == '!' || p[j] == '^'))
				j++;
			if (j < to && p[j] == ']')
				j++;
			while (j < to && p[j] != ']')
				j++;
			if (j < to) {
				i = j + 1;
				continue;
			}
		} else if (p[i] == '(') {
			depth++;
		} else if (p[i] == ')') {
			depth--;
		} else if (p[i] == '|' && depth == 0) {
			return i;
		}
		i++;
	}
	return to;
}

static int class_match(const char *name, size_t nl, unsigned char c)
{
#define IS(n, f) if (nl == sizeof(n) - 1 && !strncmp(name, n, nl)) return f(c) != 0
	IS("alpha", isalpha); IS("digit", isdigit); IS("alnum", isalnum);
	IS("upper", isupper); IS("lower", islower); IS("space", isspace);
	IS("blank", isblank); IS("punct", ispunct); IS("print", isprint);
	IS("graph", isgraph); IS("cntrl", iscntrl); IS("xdigit", isxdigit);
#undef IS
	return 0;
}

/* Bracket expression at p[0] == '['; sets *used to its length. Returns 1 when
 * c matches, 0 when not, -1 when it is no bracket expression (literal '['). */
static int bracket(const char *p, size_t pl, unsigned char c, size_t *used)
{
	size_t i = 1;
	int neg = 0, ok = 0, first = 1;

	if (i < pl && (p[i] == '!' || p[i] == '^')) {
		neg = 1;
		i++;
	}
	for (;; i++) {
		unsigned char lo;
		if (i >= pl)
			return -1;
		if (p[i] == ']' && !first)
			break;
		first = 0;
		if (p[i] == '[' && i + 1 < pl && p[i + 1] == ':') {
			size_t k = i + 2;
			while (k + 1 < pl && !(p[k] == ':' && p[k + 1] == ']'))
				k++;
			if (k + 1 < pl) {
				if (class_match(p + i + 2, k - i - 2, c))
					ok = 1;
				i = k + 1;
				continue;
			}
		}
		if (p[i] == '\\' && i + 1 < pl)
			i++;
		lo = (unsigned char)p[i];
		if (i + 2 < pl && p[i + 1] == '-' && p[i + 2] != ']') {
			unsigned char hi;
			i += 2;
			if (p[i] == '\\' && i + 1 < pl)
				i++;
			hi = (unsigned char)p[i];
			if (lo <= c && c <= hi)
				ok = 1;
		} else if (lo == c) {
			ok = 1;
		}
	}
	*used = i + 1;
	return ok != neg;
}

/* One extglob group: kind is one of ? * + @ !, alternatives are
 * p[from..to), rest is the pattern after the group. */
static int group_match(char kind, const char *p, size_t from, size_t to,
		       const char *rest, size_t rl, const char *s, size_t sl)
{
	size_t i, a, b;

	if (kind == '!') {
		for (i = 0; i <= sl; i++) {
			int any = 0;
			for (a = from;; a = b + 1) {
				b = alt_end(p, a, to);
				if (gmatch(p + a, b - a, s, i)) {
					any = 1;
					break;
				}
				if (b >= to)
					break;
			}
			if (!any && gmatch(rest, rl, s + i, sl - i))
				return 1;
		}
		return 0;
	}
	if ((kind == '?' || kind == '*') && gmatch(rest, rl, s, sl))
		return 1;
	for (a = from;; a = b + 1) {
		b = alt_end(p, a, to);
		for (i = (kind == '*' || kind == '+') ? 1 : 0; i <= sl; i++) {
			if (!gmatch(p + a, b - a, s, i))
				continue;
			if (kind == '?' || kind == '@') {
				if (gmatch(rest, rl, s + i, sl - i))
					return 1;
			} else if (i > 0) {
				/* one more round: "*(alts)rest" on what is left */
				size_t gl = to - from, k;
				char *np = xmalloc(gl + rl + 4);
				int r;
				np[0] = '*';
				np[1] = '(';
				memcpy(np + 2, p + from, gl);
				np[2 + gl] = ')';
				memcpy(np + 3 + gl, rest, rl);
				k = 3 + gl + rl;
				r = gmatch(np, k, s + i, sl - i);
				free(np);
				if (r)
					return 1;
			}
		}
		if (b >= to)
			break;
	}
	return 0;
}

static int gmatch(const char *p, size_t pl, const char *s, size_t sl)
{
	size_t i;

	if (pl == 0)
		return sl == 0;
	if (pl > 1 && p[1] == '(' && strchr("?*+@!", p[0])) {
		size_t e = group_end(p, pl, 1);
		if (e < pl)
			return group_match(p[0], p, 2, e, p + e + 1, pl - e - 1, s, sl);
	}
	switch (p[0]) {
	case '*':
		for (i = 0; i <= sl; i++)
			if (gmatch(p + 1, pl - 1, s + i, sl - i))
				return 1;
		return 0;
	case '?':
		return sl > 0 && gmatch(p + 1, pl - 1, s + 1, sl - 1);
	case '[': {
		size_t used;
		int r;
		if (sl == 0)
			return 0;
		r = bracket(p, pl, (unsigned char)s[0], &used);
		if (r >= 0)
			return r && gmatch(p + used, pl - used, s + 1, sl - 1);
		break;
	}
	case '\\':
		if (pl > 1)
			return sl > 0 && p[1] == s[0] && gmatch(p + 2, pl - 2, s + 1, sl - 1);
		break;
	}
	return sl > 0 && p[0] == s[0] && gmatch(p + 1, pl - 1, s + 1, sl - 1);
}

static int glob_match(const char *pat, const char *str)
{
	return gmatch(pat, strlen(pat), str, strlen(str));
}

/* ------------------------------------------------------------- the routing */

static char **args;	/* arguments after the subcommand */
static int nargs;

/* bash wrapper's args_match: tokens of an implemented.txt line after the
 * subcommand. A token is a glob for one argument, "<glob>..." for one or more
 * and "..." for any rest. */
static int args_match(char **tok, int ntok)
{
	int n = 0, k;

	for (k = 0; k < ntok; k++) {
		char *t = tok[k];
		size_t tl = strlen(t);

		if (!strcmp(t, "..."))
			return 1;
		if (tl >= 3 && !strcmp(t + tl - 3, "...")) {
			char *g = xmalloc(tl);
			int ok;
			memcpy(g, t, tl - 3);
			g[tl - 3] = 0;
			ok = n < nargs && glob_match(g, args[n]);
			if (ok) {
				n++;
				while (n < nargs && glob_match(g, args[n]))
					n++;
			}
			free(g);
			if (!ok)
				return 0;
		} else {
			if (!(n < nargs && glob_match(t, args[n])))
				return 0;
			n++;
		}
	}
	return n == nargs;
}

static char *read_file(const char *path, size_t *len)
{
	FILE *f = fopen(path, "rb");
	char *buf;
	size_t n = 0, cap = 65536;

	if (!f)
		return NULL;
	buf = xmalloc(cap + 1);
	for (;;) {
		size_t r = fread(buf + n, 1, cap - n, f);
		n += r;
		if (n < cap)
			break;
		cap *= 2;
		buf = realloc(buf, cap + 1);
		if (!buf)
			die("out of memory");
	}
	fclose(f);
	buf[n] = 0;
	*len = n;
	return buf;
}

static int is_space(char c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

/* The first line of implemented.txt for `sub` whose tokens match; returns the
 * line (tokens joined with one space) or NULL. */
static char *find_match(const char *file, const char *sub)
{
	size_t len, ls, le;
	char *buf = read_file(file, &len), *res = NULL;

	if (!buf)
		return NULL;
	for (ls = 0; ls < len; ls = le + 1) {
		char *line, *tok[4096], *h;
		int ntok = 0;

		for (le = ls; le < len && buf[le] != '\n'; le++)
			;
		line = xmalloc(le - ls + 1);
		memcpy(line, buf + ls, le - ls);
		line[le - ls] = 0;
		if ((h = strchr(line, '#')))
			*h = 0;
		for (h = line; *h && ntok < 4096;) {
			while (*h && is_space(*h))
				h++;
			if (!*h)
				break;
			tok[ntok++] = h;
			while (*h && !is_space(*h))
				h++;
			if (*h)
				*h++ = 0;
		}
		if (ntok > 0 && !strcmp(tok[0], sub) &&
		    (ntok == 1 || args_match(tok + 1, ntok - 1))) {
			size_t total = 1;
			int k;
			for (k = 0; k < ntok; k++)
				total += strlen(tok[k]) + 1;
			res = xmalloc(total);
			res[0] = 0;
			for (k = 0; k < ntok; k++) {
				if (k)
					strcat(res, " ");
				strcat(res, tok[k]);
			}
			free(line);
			break;
		}
		free(line);
	}
	free(buf);
	return res;
}

static const char *conf_get(const char *conf, const char *key)
{
	size_t kl = strlen(key);
	const char *p = conf;

	while (*p) {
		const char *e = strchr(p, '\n');
		size_t l = e ? (size_t)(e - p) : strlen(p);
		if (l > kl && !strncmp(p, key, kl) && p[kl] == '=') {
			char *v = xmalloc(l - kl);
			memcpy(v, p + kl + 1, l - kl - 1);
			v[l - kl - 1] = 0;
			if (l - kl - 1 > 0 && v[l - kl - 2] == '\r')
				v[l - kl - 2] = 0;
			return v;
		}
		if (!e)
			break;
		p = e + 1;
	}
	return NULL;
}

/* Subcommand of a call, as the bash wrapper finds it. */
static const char *find_sub(const char *name, char **av, int ac)
{
	const char *info = NULL;
	int i;

	nargs = 0;
	args = av;
	if (!strncmp(name, "git-", 4)) {
		args = av;
		nargs = ac;
		return name + 4;
	}
	if (!strcmp(name, "scalar")) {
		args = av;
		nargs = ac;
		return "scalar";
	}
	for (i = 0; i < ac; i++) {
		const char *a = av[i];

		if (!strcmp(a, "-C") || !strcmp(a, "-c") || !strcmp(a, "--git-dir") ||
		    !strcmp(a, "--work-tree") || !strcmp(a, "--namespace") ||
		    !strcmp(a, "--config-env") || !strcmp(a, "--attr-source") ||
		    !strcmp(a, "--super-prefix") || !strcmp(a, "--list-cmds")) {
			i++;
		} else if (!strcmp(a, "--version") || !strcmp(a, "-v")) {
			if (!info)
				info = "--version";
		} else if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
			if (!info)
				info = "--help";
		} else if (!strcmp(a, "--exec-path") || !strcmp(a, "--html-path") ||
			   !strcmp(a, "--man-path") || !strcmp(a, "--info-path")) {
			if (!info)
				info = a;
		} else if (a[0] == '-') {
			/* other option */
		} else {
			args = av + i + 1;
			nargs = ac - i - 1;
			return a;
		}
	}
	return info ? info : "--help";
}

/* ------------------------------------------------------------- platform */

#ifdef _WIN32

static char *to_utf8(const wchar_t *w)
{
	int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
	char *s = xmalloc(n + 1);
	WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
	return s;
}

static wchar_t *to_wide(const char *s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
	wchar_t *w = xmalloc((n + 1) * sizeof(wchar_t));
	MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
	return w;
}

/* "/c/dir" (MSYS) to "C:/dir"; anything else unchanged. */
static char *native_path(const char *p)
{
	char *r = xstrdup(p);
	if (r[0] == '/' && isalpha((unsigned char)r[1]) && (r[2] == '/' || !r[2])) {
		r[0] = r[1];
		r[1] = ':';
		if (!r[2]) {
			r = realloc(r, 4);
			strcpy(r + 2, "/");
		}
	}
	return r;
}

static void append_tap(const char *line)
{
	wchar_t *env = _wgetenv(L"RGIT_CONFORMANCE_TAP"), *w;
	char *u, *np;
	HANDLE h;
	DWORD done;

	if (!env || !*env)
		return;
	u = to_utf8(env);
	np = native_path(u);
	w = to_wide(np);
	h = CreateFileW(w, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
			NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h != INVALID_HANDLE_VALUE) {
		WriteFile(h, line, (DWORD)strlen(line), &done, NULL);
		CloseHandle(h);
	}
	free(u);
	free(np);
	free(w);
}

/* Starts `app` (a native program) with the command line `"argv0" rest`, waits
 * and returns its exit code. When `script` is set, app is the shell and
 * script its first argument. */
static int run_program(const char *app, const char *argv0, const char *script, const wchar_t *rest)
{
	wchar_t *wapp = to_wide(app), *wa0 = to_wide(argv0), *wsc = script ? to_wide(script) : NULL;
	size_t cl = wcslen(wa0) + wcslen(rest) + (wsc ? wcslen(wsc) + 3 : 0) + 8;
	wchar_t *cmd = xmalloc(cl * sizeof(wchar_t));
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;
	DWORD code = 127;

	if (wsc)
		swprintf(cmd, cl, L"\"%ls\" \"%ls\" %ls", wa0, wsc, rest);
	else
		swprintf(cmd, cl, L"\"%ls\" %ls", wa0, rest);
	memset(&si, 0, sizeof(si));
	si.cb = sizeof(si);
	si.dwFlags = STARTF_USESTDHANDLES;
	si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
	si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
	si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
	if (!CreateProcessW(wapp, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
		fprintf(stderr, "fallback-git: cannot run %s (error %lu)\n", app, GetLastError());
		return 127;
	}
	WaitForSingleObject(pi.hProcess, INFINITE);
	GetExitCodeProcess(pi.hProcess, &code);
	CloseHandle(pi.hProcess);
	CloseHandle(pi.hThread);
	return (int)code;
}

static int file_exists(const char *p)
{
	wchar_t *w = to_wide(p);
	DWORD a = GetFileAttributesW(w);
	free(w);
	return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* The command line after the program name, as it was written. */
static const wchar_t *rest_of_command_line(const wchar_t *cl)
{
	if (*cl == L'"') {
		cl++;
		while (*cl && *cl != L'"')
			cl++;
		if (*cl)
			cl++;
	} else {
		while (*cl && *cl != L' ' && *cl != L'\t')
			cl++;
	}
	while (*cl == L' ' || *cl == L'\t')
		cl++;
	return cl;
}

int main(void)
{
	wchar_t wexe[32768];
	const wchar_t *cmdline = GetCommandLineW(), *rest;
	wchar_t **wargv;
	int ac, i;
	char *exe, *dir, *name, *conf, *sub, *matched, *ref, *rgit, *impl, *target, **av;
	size_t len;
	DWORD n = GetModuleFileNameW(NULL, wexe, 32768);

	if (!n || n >= 32768)
		die("cannot find myself");
	exe = to_utf8(wexe);
	for (i = 0; exe[i]; i++)
		if (exe[i] == '\\')
			exe[i] = '/';
	name = strrchr(exe, '/');
	dir = xstrdup(exe);
	dir[name - exe] = 0;
	name = xstrdup(name + 1);
	len = strlen(name);
	if (len > 4 && !_stricmp(name + len - 4, ".exe"))
		name[len - 4] = 0;

	conf = xmalloc(strlen(dir) + 32);
	sprintf(conf, "%s/.fallback-git.conf", dir);
	{
		char *c = read_file(conf, &len);
		if (!c)
			die("cannot read .fallback-git.conf next to the program");
		conf = c;
	}
	rgit = (char *)conf_get(conf, "RGIT");
	ref = (char *)conf_get(conf, "REF");
	impl = (char *)conf_get(conf, "IMPLEMENTED");
	if (!rgit || !ref || !impl)
		die("incomplete .fallback-git.conf");

	wargv = CommandLineToArgvW(cmdline, &ac);
	if (!wargv)
		die("cannot parse the command line");
	av = xmalloc(sizeof(char *) * (ac + 1));
	for (i = 1; i < ac; i++)
		av[i - 1] = to_utf8(wargv[i]);
	ac--;
	rest = rest_of_command_line(cmdline);

	sub = (char *)find_sub(name, av, ac);
	matched = find_match(impl, sub);
	if (matched) {
		char *l = xmalloc(strlen(matched) + 32);
		sprintf(l, "# rgit-routed: %s\n", matched);
		append_tap(l);
		return run_program(rgit, exe, NULL, rest);
	}
	{
		char *l = xmalloc(strlen(sub) + 32);
		sprintf(l, "# rgit-forwarded: %s\n", sub);
		append_tap(l);
	}
	{
		const wchar_t *e = _wgetenv(L"GIT_EXEC_PATH");
		if (!e || !*e)
			SetEnvironmentVariableW(L"GIT_EXEC_PATH", to_wide(ref));
	}
	target = xmalloc(strlen(ref) + strlen(name) + 8);
	sprintf(target, "%s/%s.exe", ref, name);
	if (file_exists(target))
		return run_program(target, target, NULL, rest);
	sprintf(target, "%s/%s", ref, name);
	{
		const char *sh = conf_get(conf, "SH");
		if (!file_exists(target) || !sh)
			die("no such program in the reference build");
		return run_program(sh, sh, target, rest);
	}
}

#else /* POSIX, only used to test the wrapper against the bash one */

static void append_tap(const char *line)
{
	const char *p = getenv("RGIT_CONFORMANCE_TAP");
	int fd;

	if (!p || !*p)
		return;
	fd = open(p, O_WRONLY | O_APPEND | O_CREAT, 0666);
	if (fd >= 0) {
		if (write(fd, line, strlen(line)) < 0)
			;
		close(fd);
	}
}

int main(int argc, char **argv)
{
	char *name, *conf, *sub, *matched, *ref, *rgit, *impl, *self, *dir, *target;
	char exe[4096];
	ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
	size_t len;
	char *c;

	if (n < 0)
		die("cannot find myself");
	exe[n] = 0;
	self = xstrdup(exe);
	dir = xstrdup(exe);
	*strrchr(dir, '/') = 0;
	name = strrchr(argv[0], '/');
	name = xstrdup(name ? name + 1 : argv[0]);
	conf = xmalloc(strlen(dir) + 32);
	sprintf(conf, "%s/.fallback-git.conf", dir);
	c = read_file(conf, &len);
	if (!c)
		die("cannot read .fallback-git.conf next to the program");
	rgit = (char *)conf_get(c, "RGIT");
	ref = (char *)conf_get(c, "REF");
	impl = (char *)conf_get(c, "IMPLEMENTED");
	if (!rgit || !ref || !impl)
		die("incomplete .fallback-git.conf");
	(void)self;

	sub = (char *)find_sub(name, argv + 1, argc - 1);
	matched = find_match(impl, sub);
	if (matched) {
		char *l = xmalloc(strlen(matched) + 32);
		sprintf(l, "# rgit-routed: %s\n", matched);
		append_tap(l);
		argv[0] = name;
		execv(rgit, argv);
		die("cannot run rgit");
	}
	{
		char *l = xmalloc(strlen(sub) + 32);
		sprintf(l, "# rgit-forwarded: %s\n", sub);
		append_tap(l);
	}
	if (!getenv("GIT_EXEC_PATH") || !*getenv("GIT_EXEC_PATH"))
		setenv("GIT_EXEC_PATH", ref, 1);
	target = xmalloc(strlen(ref) + strlen(name) + 2);
	sprintf(target, "%s/%s", ref, name);
	argv[0] = name;
	execv(target, argv);
	die("cannot run the reference program");
	return 127;
}
#endif
