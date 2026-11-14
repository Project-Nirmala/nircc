#include <ctype.h>
#include "cc.h"

#define MAX_COND 64
#define MAX_INCLUDE 16
#define MAX_EXPAND 32

struct macro {
	char *name;
	char *value;
	struct macro *next;
};

struct sb {
	char *data;
	size_t len;
	size_t cap;
};

static struct macro *macros;
static int inc_depth;

static void sb_add(struct sb *b, const char *s, size_t n)
{
	if (b->len + n + 1 > b->cap) {
		b->cap = (b->len + n + 1) * 2;
		b->data = realloc(b->data, b->cap);
		if (!b->data)
			die("out of memory");
	}
	memcpy(b->data + b->len, s, n);
	b->len += n;
	b->data[b->len] = '\0';
}

static struct macro *find_macro(const char *name, size_t n)
{
	struct macro *m;

	for (m = macros; m; m = m->next)
		if (strlen(m->name) == n && strncmp(m->name, name, n) == 0)
			return m;
	return NULL;
}

void pp_define(const char *name, const char *value)
{
	struct macro *m;

	m = find_macro(name, strlen(name));
	if (!m) {
		m = xalloc(sizeof *m);
		m->name = xstrdup(name);
		m->next = macros;
		macros = m;
	}
	m->value = xstrdup(value);
}

static void pp_undef(const char *name, size_t n)
{
	struct macro **pp;

	for (pp = &macros; *pp; pp = &(*pp)->next)
		if (strlen((*pp)->name) == n
		    && strncmp((*pp)->name, name, n) == 0) {
			*pp = (*pp)->next;
			return;
		}
}

static void expand(const char *s, struct sb *out, int depth, int line)
{
	const char *start;
	struct macro *m;
	char quote;

	while (*s) {
		if (*s == '"' || *s == '\'') {
			quote = *s;
			start = s++;
			while (*s && *s != quote) {
				if (*s == '\\' && s[1])
					s++;
				s++;
			}
			if (*s)
				s++;
			sb_add(out, start, (size_t)(s - start));
		} else if (isalpha((unsigned char)*s) || *s == '_') {
			start = s;
			while (isalnum((unsigned char)*s) || *s == '_')
				s++;
			m = find_macro(start, (size_t)(s - start));
			if (m && depth < MAX_EXPAND)
				expand(m->value, out, depth + 1, line);
			else
				sb_add(out, start, (size_t)(s - start));
		} else {
			sb_add(out, s, 1);
			s++;
		}
	}
}

static char *strip(const char *src)
{
	struct sb b;
	const char *p;
	char quote;

	b.data = NULL;
	b.len = 0;
	b.cap = 0;
	sb_add(&b, "", 0);
	p = src;
	while (*p) {
		if (p[0] == '\\' && p[1] == '\n') {
			p += 2;
		} else if (p[0] == '/' && p[1] == '*') {
			p += 2;
			while (*p && !(p[0] == '*' && p[1] == '/')) {
				if (*p == '\n')
					sb_add(&b, "\n", 1);
				p++;
			}
			if (*p)
				p += 2;
			sb_add(&b, " ", 1);
		} else if (*p == '"' || *p == '\'') {
			quote = *p;
			sb_add(&b, p++, 1);
			while (*p && *p != quote && *p != '\n') {
				if (*p == '\\' && p[1])
					sb_add(&b, p++, 1);
				sb_add(&b, p++, 1);
			}
			if (*p == quote)
				sb_add(&b, p++, 1);
		} else {
			sb_add(&b, p++, 1);
		}
	}
	return b.data;
}

static const char *skip_ws(const char *s)
{
	while (*s == ' ' || *s == '\t')
		s++;
	return s;
}

static size_t ident_len(const char *s)
{
	size_t n;

	n = 0;
	while (isalnum((unsigned char)s[n]) || s[n] == '_')
		n++;
	return n;
}

static int eval_if(const char *s, int line)
{
	struct sb b;
	const char *p;
	size_t n;
	int paren;

	b.data = NULL;
	b.len = 0;
	b.cap = 0;
	sb_add(&b, "", 0);
	p = skip_ws(s);
	while (*p) {
		if (strncmp(p, "defined", 7) == 0 && !isalnum((unsigned char)p[7])
		    && p[7] != '_') {
			p = skip_ws(p + 7);
			paren = *p == '(';
			if (paren)
				p = skip_ws(p + 1);
			n = ident_len(p);
			sb_add(&b, find_macro(p, n) ? "1" : "0", 1);
			p = skip_ws(p + n);
			if (paren && *p == ')')
				p++;
		} else {
			sb_add(&b, p++, 1);
		}
	}
	{
		struct sb e;

		e.data = NULL;
		e.len = 0;
		e.cap = 0;
		sb_add(&e, "", 0);
		expand(b.data, &e, 0, line);
		return strtol(skip_ws(e.data), NULL, 0) != 0;
	}
}

static char *dir_of(const char *path)
{
	char *d;
	char *slash;

	d = xstrdup(path);
	slash = strrchr(d, '/');
	if (slash)
		slash[1] = '\0';
	else
		d[0] = '\0';
	return d;
}

char *preprocess(const char *src, const char *path)
{
	struct sb out;
	struct sb line;
	struct sb tmp;
	char *text;
	const char *p;
	const char *q;
	const char *eol;
	char *incpath;
	char *incsrc;
	char *incout;
	char *dir;
	char quote;
	size_t n;
	int active[MAX_COND];
	int taken[MAX_COND];
	int top;
	int lineno;
	int skipping;

	out.data = NULL;
	out.len = 0;
	out.cap = 0;
	sb_add(&out, "", 0);
	if (inc_depth == 0) {
		pp_define("__STDC__", "1");
		pp_define(tg->bits == 64 ? "__x86_64__" : "__i386__", "1");
	}
	text = strip(src);
	dir = dir_of(path);
	top = 0;
	active[0] = 1;
	taken[0] = 1;
	lineno = 0;
	p = text;
	while (*p) {
		lineno++;
		eol = strchr(p, '\n');
		if (!eol)
			eol = p + strlen(p);
		line.data = NULL;
		line.len = 0;
		line.cap = 0;
		sb_add(&line, p, (size_t)(eol - p));
		q = skip_ws(line.data);
		skipping = !active[top];
		if (*q == '#') {
			q = skip_ws(q + 1);
			n = ident_len(q);
			if ((n == 5 && strncmp(q, "ifdef", 5) == 0)
			    || (n == 6 && strncmp(q, "ifndef", 6) == 0)) {
				const char *a;
				int found;

				a = skip_ws(q + n);
				found = find_macro(a, ident_len(a)) != NULL;
				if (n == 6)
					found = !found;
				if (top + 1 >= MAX_COND)
					die_at(lineno, "conditionals too deep");
				top++;
				active[top] = active[top - 1] && found;
				taken[top] = active[top];
			} else if (n == 2 && strncmp(q, "if", 2) == 0) {
				if (top + 1 >= MAX_COND)
					die_at(lineno, "conditionals too deep");
				top++;
				active[top] = active[top - 1]
				    && eval_if(q + 2, lineno);
				taken[top] = active[top];
			} else if (n == 4 && strncmp(q, "elif", 4) == 0) {
				if (top == 0)
					die_at(lineno, "#elif without #if");
				active[top] = active[top - 1] && !taken[top]
				    && eval_if(q + 4, lineno);
				taken[top] = taken[top] || active[top];
			} else if (n == 4 && strncmp(q, "else", 4) == 0) {
				if (top == 0)
					die_at(lineno, "#else without #if");
				active[top] = active[top - 1] && !taken[top];
				taken[top] = 1;
			} else if (n == 5 && strncmp(q, "endif", 5) == 0) {
				if (top == 0)
					die_at(lineno, "#endif without #if");
				top--;
			} else if (!skipping && n == 6
				   && strncmp(q, "define", 6) == 0) {
				const char *a;
				char *name;
				size_t nl;

				a = skip_ws(q + 6);
				nl = ident_len(a);
				if (!nl)
					die_at(lineno, "macro name missing");
				if (a[nl] == '(')
					die_at(lineno,
					       "function-like macros unsupported");
				name = xalloc(nl + 1);
				memcpy(name, a, nl);
				pp_define(name, skip_ws(a + nl));
			} else if (!skipping && n == 5
				   && strncmp(q, "undef", 5) == 0) {
				const char *a;

				a = skip_ws(q + 5);
				pp_undef(a, ident_len(a));
			} else if (!skipping && n == 7
				   && strncmp(q, "include", 7) == 0) {
				q = skip_ws(q + 7);
				if (*q != '"')
					die_at(lineno, "only \"file\" includes");
				quote = *q++;
				n = 0;
				while (q[n] && q[n] != quote)
					n++;
				incpath = xalloc(strlen(dir) + n + 1);
				strcpy(incpath, dir);
				memcpy(incpath + strlen(dir), q, n);
				if (inc_depth >= MAX_INCLUDE)
					die_at(lineno, "include nested too deep");
				incsrc = read_file(incpath);
				inc_depth++;
				incout = preprocess(incsrc, incpath);
				inc_depth--;
				free(incsrc);
				sb_add(&out, incout, strlen(incout));
			} else if (!skipping && n == 5
				   && strncmp(q, "error", 5) == 0) {
				die_at(lineno, "#error %s", skip_ws(q + 5));
			}
		} else if (!skipping) {
			tmp.data = NULL;
			tmp.len = 0;
			tmp.cap = 0;
			sb_add(&tmp, "", 0);
			expand(line.data, &tmp, 0, lineno);
			sb_add(&out, tmp.data, tmp.len);
			free(tmp.data);
		}
		sb_add(&out, "\n", 1);
		free(line.data);
		p = *eol ? eol + 1 : eol;
	}
	if (top != 0)
		die_at(lineno, "unterminated #if");
	return out.data;
}