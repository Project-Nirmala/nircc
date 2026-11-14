#include "cc.h"

struct kw {
	const char *name;
	enum tok_kind kind;
};

static const struct kw kws[] = {
	{ "int", T_KW_INT },
	{ "return", T_KW_RETURN },
	{ "if", T_KW_IF },
	{ "else", T_KW_ELSE },
	{ "while", T_KW_WHILE },
	{ "for", T_KW_FOR },
	{ "do", T_KW_DO },
	{ "break", T_KW_BREAK },
	{ "continue", T_KW_CONTINUE },
	{ "char", T_KW_CHAR },
	{ "long", T_KW_LONG },
	{ "void", T_KW_VOID },
	{ "sizeof", T_KW_SIZEOF },
	{ "switch", T_KW_SWITCH },
	{ "case", T_KW_CASE },
	{ "default", T_KW_DEFAULT },
	{ "goto", T_KW_GOTO },
	{ "struct", T_KW_STRUCT },
	{ "union", T_KW_UNION },
	{ "enum", T_KW_ENUM },
	{ "typedef", T_KW_TYPEDEF },
	{ "static", T_KW_STATIC },
	{ "extern", T_KW_EXTERN },
	{ "const", T_KW_CONST },
	{ "volatile", T_KW_CONST },
	{ "unsigned", T_KW_UNSIGNED }, 
	{ "signed", T_KW_SIGNED }, 
	{ "short", T_KW_SHORT },
	{ NULL, T_EOF }
};

struct op {
	const char *text;
	enum tok_kind kind;
};

static const struct op ops[] = {
	{ "<<=", T_SHLASSIGN }, { ">>=", T_SHRASSIGN }, { "...", T_ELLIPSIS },
	{ "->", T_ARROW }, { "++", T_INC }, { "--", T_DEC },
	{ "<<", T_SHL }, { ">>", T_SHR },
	{ "<=", T_LE }, { ">=", T_GE }, { "==", T_EQ }, { "!=", T_NE },
	{ "&&", T_ANDAND }, { "||", T_OROR },
	{ "+=", T_ADDASSIGN }, { "-=", T_SUBASSIGN }, { "*=", T_MULASSIGN },
	{ "/=", T_DIVASSIGN }, { "%=", T_MODASSIGN }, { "&=", T_ANDASSIGN },
	{ "|=", T_ORASSIGN }, { "^=", T_XORASSIGN },
	{ ".", T_DOT },
	{ "+", T_PLUS }, { "-", T_MINUS }, { "*", T_STAR },
	{ "/", T_SLASH }, { "%", T_PERCENT },
	{ "<", T_LT }, { ">", T_GT }, { "=", T_ASSIGN },
	{ "(", T_LPAREN }, { ")", T_RPAREN }, { ",", T_COMMA },
	{ "{", T_LBRACE }, { "}", T_RBRACE }, { ";", T_SEMI },
	{ "[", T_LBRACKET }, { "]", T_RBRACKET }, { "&", T_AMP }, { "!", T_BANG },
	{ "?", T_QUESTION }, { ":", T_COLON }, { "|", T_PIPE },
	{ "^", T_CARET }, { "~", T_TILDE },
	{ NULL, T_EOF }
};

static int is_ident_start(int c)
{
	return isalpha(c) || c == '_';
}

static int is_ident_char(int c)
{
	return isalnum(c) || c == '_';
}

static int escape(const char **pp, int line)
{
	const char *p;
	int v;
	int n;

	p = *pp;
	if (*p != '\\') {
		*pp = p + 1;
		return (unsigned char)*p;
	}
	p++;
	switch (*p) {
	case 'n': v = '\n'; break;
	case 't': v = '\t'; break;
	case 'r': v = '\r'; break;
	case 'a': v = 7; break;
	case 'b': v = 8; break;
	case 'f': v = 12; break;
	case 'v': v = 11; break;
	case 'x':
		p++;
		v = 0;
		while (isxdigit((unsigned char)*p)) {
			v = v * 16 + (isdigit((unsigned char)*p) ? *p - '0'
			    : (tolower((unsigned char)*p) - 'a' + 10));
			p++;
		}
		*pp = p;
		return v & 255;
	case '\0':
		die_at(line, "bad escape");
		return 0;
	default:
		if (*p >= '0' && *p <= '7') {
			v = 0;
			for (n = 0; n < 3 && *p >= '0' && *p <= '7'; n++)
				v = v * 8 + (*p++ - '0');
			*pp = p;
			return v & 255;
		}
		v = (unsigned char)*p;
		break;
	}
	*pp = p + 1;
	return v;
}

struct token *lex_all(const char *src)
{
	struct token *toks;
	size_t cap;
	size_t n;
	const char *p;
	const char *start;
	int line;
	int i;
	size_t len;

	cap = 64;
	n = 0;
	toks = xalloc(cap * sizeof *toks);
	line = 1;
	p = src;
	
	for (;;) {
		while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
			if (*p == '\n')
				line++;
			p++;
		}
		if (p[0] == '/' && p[1] == '*') {
			p += 2;
			while (*p && !(p[0] == '*' && p[1] == '/')) {
				if (*p == '\n')
					line++;
				p++;
			}
			if (!*p)
				die_at(line, "unterminated comment");
			p += 2;
			continue;
		}
		if (n + 1 >= cap) {
			struct token *bigger;

			bigger = xalloc(cap * 2 * sizeof *toks);
			memcpy(bigger, toks, n * sizeof *toks);
			toks = bigger;
			cap *= 2;
		}
		toks[n].line = line;
		toks[n].ival = 0;
		toks[n].text = NULL;
		if (!*p) {
			toks[n++].kind = T_EOF;
			return toks;
		}
		if (isdigit((unsigned char)*p)) {
			toks[n].kind = T_NUM;
			toks[n].ival = strtol(p, (char **)&p, 0);
			while (*p == 'u' || *p == 'U' || *p == 'l' || *p == 'L')
				p++;
			n++;
			continue;
		}
		if (is_ident_start((unsigned char)*p)) {
			start = p;
			while (is_ident_char((unsigned char)*p))
				p++;
			len = (size_t)(p - start);
			toks[n].kind = T_IDENT;
			toks[n].text = xstrndup(start, len);
			for (i = 0; kws[i].name; i++)
				if (strcmp(kws[i].name, toks[n].text) == 0)
					toks[n].kind = kws[i].kind;
			n++;
			continue;
		}
		if (*p == '\'') {
			p++;
			toks[n].ival = (signed char)escape(&p, line);
			if (*p != '\'')
				die_at(line, "bad character literal");
			p++;
			toks[n].kind = T_NUM;
			n++;
			continue;
		}
		if (*p == '"') {
			char *text;
			size_t slen;

			p++;
			text = xalloc(strlen(p) + 1);
			slen = 0;
			while (*p != '"') {
				if (*p == '\0' || *p == '\n')
					die_at(line, "unterminated string");
				text[slen++] = (char)escape(&p, line);
			}
			p++;
			toks[n].kind = T_STR;
			toks[n].text = text;
			toks[n].len = (int)slen;
			n++;
			continue;
		}
		for (i = 0; ops[i].text; i++) {
			len = strlen(ops[i].text);
			if (strncmp(p, ops[i].text, len) == 0)
				break;
		}
		if (!ops[i].text)
			die_at(line, "unexpected character '%c'", *p);
		toks[n++].kind = ops[i].kind;
		p += len;
	}
}
