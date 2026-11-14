#include "cc.h"

enum { S_LOCAL, S_GLOBAL, S_TYPEDEF, S_ENUM, S_FUNC };

struct sym {
	char *name;
	int kind;
	struct type *ty;
	int offset;
	int nparams;
	long ival;
	struct sym *next;
};

static struct token *cur;

static struct sym *syms;
static struct sym *funcs;
static struct sym *scope_start;

struct node *g_globals;
struct node *g_strings;

static int frame;
static int brk_depth;
static int cont_depth;

static struct node *new_node(enum node_kind kind, int line)
{
	struct node *n;

	n = xalloc(sizeof *n);
	n->kind = kind;
	n->line = line;
	return n;
}

static void expect(enum tok_kind kind, const char *what)
{
	if (cur->kind != kind)
		die_at(cur->line, "expected %s", what);
	cur++;
}

static int accept(enum tok_kind kind)
{
	if (cur->kind != kind)
		return 0;
	cur++;
	return 1;
}

static void advance(void)
{
	cur++;
}

static struct sym *lookup(const char *name)
{
	struct sym *s;

	for (s = syms; s; s = s->next)
		if (strcmp(s->name, name) == 0)
			return s;
	return NULL;
}

static struct sym *find_func(const char *name)
{
	struct sym *s;

	for (s = funcs; s; s = s->next)
		if (strcmp(s->name, name) == 0)
			return s;
	return NULL;
}

static void add_func(char *name, struct type *ret, int nparams)
{
	struct sym *s;

	s = find_func(name);
	if (!s) {
		s = xalloc(sizeof *s);
		s->name = name;
		s->kind = S_FUNC;
		s->next = funcs;
		funcs = s;
	}
	s->ty = ret;
	s->nparams = nparams;
}

static struct sym *add_sym(char *name, int kind, int line, int offset,
			   struct type *ty)
{
	struct sym *s;

	for (s = syms; s != scope_start; s = s->next)
		if (strcmp(s->name, name) == 0)
			die_at(line, "redefinition of '%s'", name);
	s = xalloc(sizeof *s);
	s->name = name;
	s->kind = kind;
	s->offset = offset;
	s->ty = ty;
	s->next = syms;
	syms = s;
	return s;
}

static int alloc_local(struct type *ty)
{
	frame = align_to(frame + ty->size, ty->align);
	return -frame;
}

static struct type *type_name(void);
static struct node *expr(void);
static struct node *assign(void);
static struct node *binary(int min_prec);
static struct node *cast_expr(void);
static struct node *unary(void);
static struct node *stmt(void);
static struct node *block(void);
static struct node *local_decl(void);

static struct node *num(long v)
{
	struct node *n;

	n = new_node(N_NUM, cur->line);
	n->ival = v;
	n->ty = (v > 2147483647L || v < -2147483647L - 1) ? ty_long : ty_int;
	return n;
}

static long const_eval(struct node *n)
{
	long l;
	long r;

	switch (n->kind) {
	case N_NUM:
		return n->ival;
	case N_NEG:
		return -const_eval(n->lhs);
	case N_NOT:
		return !const_eval(n->lhs);
	case N_CAST:
		return const_eval(n->lhs);
	case N_AND:
		return const_eval(n->lhs) && const_eval(n->rhs);
	case N_OR:
		return const_eval(n->lhs) || const_eval(n->rhs);
	case N_BINOP:
		l = const_eval(n->lhs);
		r = const_eval(n->rhs);
		switch (n->op) {
		case T_PLUS: return l + r;
		case T_MINUS: return l - r;
		case T_STAR: return l * r;
		case T_SLASH:
			if (!r)
				die_at(n->line, "division by zero");
			return l / r;
		case T_PERCENT:
			if (!r)
				die_at(n->line, "division by zero");
			return l % r;
		case T_LT: return l < r;
		case T_GT: return l > r;
		case T_LE: return l <= r;
		case T_GE: return l >= r;
		case T_EQ: return l == r;
		case T_NE: return l != r;
		default: break;
		}
		break;
	default:
		break;
	}
	die_at(n->line, "constant expression required");
	return 0;
}

static int token_is_type(struct token *t)
{
	switch (t->kind) {
	case T_KW_INT:
	case T_KW_CHAR:
	case T_KW_LONG:
	case T_KW_VOID:
	case T_KW_CONST:
		return 1;
	default:
		return 0;
	}
}

static struct type *specifiers(void)
{
	struct type *t;

	t = NULL;
	for (;;) {
		switch (cur->kind) {
		case T_KW_CONST:
			advance();
			continue;
		case T_KW_INT:
			if (!t)
				t = ty_int;
			advance();
			continue;
		case T_KW_CHAR:
			t = ty_char;
			advance();
			continue;
		case T_KW_LONG:
			t = ty_long;
			advance();
			continue;
		case T_KW_VOID:
			t = ty_void;
			advance();
			continue;
		default:
			return t;
		}
	}
}

static struct type *array_suffix(struct type *base)
{
	struct type *inner;
	long len;

	if (cur->kind != T_LBRACKET)
		return base;
	advance();
	len = -1;
	if (cur->kind != T_RBRACKET) {
		len = const_eval(binary(1));
		if (len <= 0)
			die_at(cur->line, "array size must be positive");
	}
	expect(T_RBRACKET, "']'");
	inner = array_suffix(base);
	return array_of(inner, len);
}

static struct type *declarator(struct type *base, char **name)
{
	while (accept(T_STAR)) {
		base = ptr_to(base);
		while (accept(T_KW_CONST))
			;
	}
	*name = NULL;
	if (cur->kind == T_IDENT) {
		*name = cur->text;
		advance();
	}
	return array_suffix(base);
}

static struct type *type_name(void)
{
	struct type *base;
	char *name;

	base = specifiers();
	if (!base)
		die_at(cur->line, "expected type");
	return declarator(base, &name);
}

static struct node *decay(struct node *n)
{
	struct node *a;

	if (n->ty->kind != TY_ARRAY)
		return n;
	a = new_node(N_ADDR, n->line);
	a->lhs = n;
	a->ty = ptr_to(n->ty->base);
	return a;
}

static int is_lvalue(struct node *n)
{
	return n->kind == N_VAR || n->kind == N_GVAR || n->kind == N_DEREF
	    || n->kind == N_MEMBER;
}

static struct node *mk_deref(struct node *p, int line)
{
	struct node *n;

	p = decay(p);
	if (!is_ptr(p->ty))
		die_at(line, "cannot dereference a non-pointer");
	if (p->ty->base->kind == TY_VOID)
		die_at(line, "cannot dereference 'void *'");
	n = new_node(N_DEREF, line);
	n->lhs = p;
	n->ty = p->ty->base;
	return n;
}

static struct node *scale(struct node *r, struct type *ptr)
{
	struct node *n;
	struct node *c;
	int size;

	size = ptr->base->size ? ptr->base->size : 1;
	if (size == 1)
		return r;
	if (r->kind == N_NUM) {
		c = new_node(N_NUM, r->line);
		c->ival = r->ival * size;
		c->ty = r->ty;
		return c;
	}
	n = new_node(N_BINOP, r->line);
	n->op = T_STAR;
	n->lhs = r;
	n->rhs = num(size);
	n->ty = ty_long;
	return n;
}

static struct node *mk_binop(int op, struct node *l, struct node *r, int line)
{
	struct node *n;
	struct node *d;
	struct node *t;
	int size;

	l = decay(l);
	r = decay(r);
	n = new_node(N_BINOP, line);
	n->op = op;
	if (op == T_PLUS && is_integer(l->ty) && is_ptr(r->ty)) {
		t = l;
		l = r;
		r = t;
	}
	if ((op == T_PLUS || op == T_MINUS) && is_ptr(l->ty)
	    && is_integer(r->ty)) {
		n->lhs = l;
		n->rhs = scale(r, l->ty);
		n->ty = l->ty;
		return n;
	}
	if (op == T_MINUS && is_ptr(l->ty) && is_ptr(r->ty)) {
		n->lhs = l;
		n->rhs = r;
		n->ty = ty_long;
		size = l->ty->base->size;
		if (size > 1) {
			d = new_node(N_BINOP, line);
			d->op = T_SLASH;
			d->lhs = n;
			d->rhs = num(size);
			d->ty = ty_long;
			return d;
		}
		return n;
	}
	n->lhs = l;
	n->rhs = r;
	if (op == T_LT || op == T_GT || op == T_LE || op == T_GE
	    || op == T_EQ || op == T_NE) {
		if (!is_scalar(l->ty) || !is_scalar(r->ty))
			die_at(line, "invalid operands to comparison");
		n->ty = ty_int;
		return n;
	}
	if (!is_integer(l->ty) || !is_integer(r->ty))
		die_at(line, "invalid operands to binary operator");
	n->ty = (l->ty->kind == TY_LONG || r->ty->kind == TY_LONG)
	    ? ty_long : ty_int;
	return n;
}

static struct node *call(void)
{
	struct node *n;
	struct node *a;
	struct node head;
	struct node *tail;
	struct sym *f;
	long count;

	n = new_node(N_CALL, cur->line);
	n->name = cur->text;
	f = find_func(cur->text);
	n->ty = f ? f->ty : ty_int;
	cur += 2;
	head.next = NULL;
	tail = &head;
	count = 0;
	if (cur->kind != T_RPAREN) {
		for (;;) {
			a = decay(assign());
			if (!is_scalar(a->ty))
				die_at(a->line, "unsupported argument type");
			tail->next = a;
			tail = a;
			count++;
			if (!accept(T_COMMA))
				break;
		}
	}
	expect(T_RPAREN, "')'");
	if (f && f->nparams >= 0 && f->nparams != count)
		die_at(n->line, "'%s' expects %d arguments", n->name,
		       f->nparams);
	n->body = head.next;
	n->ival = count;
	return n;
}

static int nstr;
static struct node *str_tail;
static struct node *gl_tail;

static struct node *add_string(struct token *t)
{
	struct node *s;
	char *buf;
	int len;
	int total;

	total = t->len;
	buf = t->text;
	while (t[1].kind == T_STR) {
		t++;
		len = total + t->len;
		{
			char *nb;

			nb = xalloc((size_t)len + 1);
			memcpy(nb, buf, (size_t)total);
			memcpy(nb + total, t->text, (size_t)t->len);
			buf = nb;
		}
		total = len;
	}
	cur = t;
	s = new_node(N_STR, cur->line);
	s->text = buf;
	s->ival = total;
	s->name = xalloc(24);
	sprintf(s->name, ".LC%d", nstr++);
	s->ty = array_of(ty_char, total + 1);
	if (str_tail)
		str_tail->next = s;
	else
		g_strings = s;
	str_tail = s;
	return s;
}

static struct node *str_ref(struct node *s, int line)
{
	struct node *e;

	e = new_node(N_STR, line);
	e->name = s->name;
	e->ty = s->ty;
	return e;
}

static void add_global_node(struct node *n)
{
	if (gl_tail)
		gl_tail->next = n;
	else
		g_globals = n;
	gl_tail = n;
}

static struct node *cond_expr(void);

static void global_var(char *name, struct type *ty, int storage, int line)
{
	struct node *g;
	struct node *items;
	struct node *it;
	struct node *tail;
	struct node *e;
	long count;
	long i;

	if (storage & 2) {
		add_sym(name, S_GLOBAL, line, 0, ty);
		return;
	}
	g = new_node(N_DECL, line);
	g->name = name;
	items = NULL;
	tail = NULL;
	count = 0;
	if (accept(T_ASSIGN)) {
		g->op = 1;
		if (ty->kind == TY_ARRAY && cur->kind == T_STR) {
			it = add_string(cur);
			advance();
			for (i = 0; i <= it->ival; i++) {
				e = num(i == it->ival ? 0
				    : (signed char)it->text[i]);
				e->ty = ty_char;
				if (tail)
					tail->next = e;
				else
					items = e;
				tail = e;
				count++;
			}
		} else if (ty->kind == TY_ARRAY) {
			expect(T_LBRACE, "'{'");
			while (cur->kind != T_RBRACE) {
				e = decay(cond_expr());
				if (e->kind != N_ADDR)
					e = num(const_eval(e));
				else if (e->lhs->kind != N_STR)
					die_at(line, "bad initializer");
				else
					e = str_ref(e->lhs, line);
				e->next = NULL;
				if (e->kind == N_NUM)
					e->ty = ty->base;
				if (tail)
					tail->next = e;
				else
					items = e;
				tail = e;
				count++;
				if (!accept(T_COMMA))
					break;
			}
			expect(T_RBRACE, "'}'");
		} else {
			e = decay(cond_expr());
			if (e->kind == N_ADDR && e->lhs->kind == N_STR)
				e = str_ref(e->lhs, line);
			else {
				e = num(const_eval(e));
				e->ty = ty;
			}
			items = e;
			count = 1;
		}
		if (ty->kind == TY_ARRAY && ty->len < 0)
			ty = array_of(ty->base, count);
		else if (ty->kind == TY_ARRAY && count > ty->len)
			die_at(line, "too many initializers");
		g->init = items;
		g->ival = count;
	} else if (ty->kind == TY_ARRAY && ty->len < 0) {
		die_at(line, "array size missing for '%s'", name);
	}
	g->ty = ty;
	add_sym(name, S_GLOBAL, line, 0, ty);
	add_global_node(g);
}

static struct node *primary(void)
{
	struct node *n;
	struct sym *s;

	if (cur->kind == T_STR) {
		n = add_string(cur);
		advance();
		return n;
	}
	if (cur->kind == T_IDENT) {
		if (cur[1].kind == T_LPAREN)
			return call();
		s = lookup(cur->text);
		if (!s)
			die_at(cur->line, "undeclared identifier '%s'",
			       cur->text);
		n = new_node(s->kind == S_GLOBAL ? N_GVAR : N_VAR, cur->line);
		n->name = s->name;
		n->offset = s->offset;
		n->ty = s->ty;
		cur++;
		return n;
	}
	if (cur->kind == T_NUM) {
		n = num(cur->ival);
		cur++;
		return n;
	}
	if (cur->kind == T_LPAREN) {
		cur++;
		n = expr();
		expect(T_RPAREN, "')'");
		return n;
	}
	die_at(cur->line, "expected expression");
	return NULL;
}

static struct node *postfix(void)
{
	struct node *n;
	struct node *idx;
	int line;

	n = primary();
	for (;;) {
		line = cur->line;
		if (cur->kind != T_LBRACKET)
			return n;
		advance();
		idx = expr();
		expect(T_RBRACKET, "']'");
		n = mk_deref(mk_binop(T_PLUS, n, idx, line), line);
	}
}

static struct node *cast_expr(void)
{
	struct node *n;
	struct type *t;
	int line;

	if (cur->kind == T_LPAREN && token_is_type(cur + 1)) {
		line = cur->line;
		advance();
		t = type_name();
		expect(T_RPAREN, "')'");
		n = new_node(N_CAST, line);
		n->lhs = decay(cast_expr());
		if (!is_scalar(n->lhs->ty) || !(is_scalar(t) || t->kind == TY_VOID))
			die_at(line, "invalid cast");
		n->ty = t;
		return n;
	}
	return unary();
}

static struct node *unary(void)
{
	struct node *n;
	struct node *o;
	struct type *t;
	int line;

	line = cur->line;
	switch (cur->kind) {
	case T_MINUS:
		advance();
		o = decay(cast_expr());
		if (!is_integer(o->ty))
			die_at(line, "invalid operand to unary '-'");
		n = new_node(N_NEG, line);
		n->lhs = o;
		n->ty = o->ty->kind == TY_LONG ? ty_long : ty_int;
		return n;
	case T_PLUS:
		advance();
		o = decay(cast_expr());
		if (!is_integer(o->ty))
			die_at(line, "invalid operand to unary '+'");
		return o;
	case T_BANG:
		advance();
		n = new_node(N_NOT, line);
		n->lhs = decay(cast_expr());
		if (!is_scalar(n->lhs->ty))
			die_at(line, "invalid operand to '!'");
		n->ty = ty_int;
		return n;
	case T_STAR:
		advance();
		return mk_deref(cast_expr(), line);
	case T_AMP:
		advance();
		o = cast_expr();
		if (!is_lvalue(o))
			die_at(line, "cannot take the address of this expression");
		n = new_node(N_ADDR, line);
		n->lhs = o;
		n->ty = ptr_to(o->ty);
		return n;
	case T_KW_SIZEOF:
		advance();
		if (cur->kind == T_LPAREN && token_is_type(cur + 1)) {
			advance();
			t = type_name();
			expect(T_RPAREN, "')'");
		} else {
			t = unary()->ty;
		}
		if (t->kind == TY_VOID || t->size == 0)
			die_at(line, "sizeof applied to an incomplete type");
		n = num(t->size);
		n->ty = ty_long;
		return n;
	default:
		return postfix();
	}
}

static int prec_of(enum tok_kind k)
{
	switch (k) {
	case T_STAR:
	case T_SLASH:
	case T_PERCENT:
		return 6;
	case T_PLUS:
	case T_MINUS:
		return 5;
	case T_LT:
	case T_GT:
	case T_LE:
	case T_GE:
		return 4;
	case T_EQ:
	case T_NE:
		return 3;
	case T_ANDAND:
		return 2;
	case T_OROR:
		return 1;
	default:
		return 0;
	}
}

static struct node *binary(int min_prec)
{
	struct node *lhs;
	struct node *rhs;
	struct node *n;
	enum tok_kind op;
	int p;
	int line;

	lhs = cast_expr();
	for (;;) {
		p = prec_of(cur->kind);
		if (p == 0 || p < min_prec)
			return lhs;
		op = cur->kind;
		line = cur->line;
		advance();
		rhs = binary(p + 1);
		if (op == T_ANDAND || op == T_OROR) {
			n = new_node(op == T_ANDAND ? N_AND : N_OR, line);
			n->lhs = decay(lhs);
			n->rhs = decay(rhs);
			if (!is_scalar(n->lhs->ty) || !is_scalar(n->rhs->ty))
				die_at(line, "invalid operands to logical operator");
			n->ty = ty_int;
			lhs = n;
		} else {
			lhs = mk_binop(op, lhs, rhs, line);
		}
	}
}

static struct node *assign(void)
{
	struct node *lhs;
	struct node *n;
	int line;

	lhs = binary(1);
	if (cur->kind != T_ASSIGN)
		return lhs;
	line = cur->line;
	if (!is_lvalue(lhs) || lhs->ty->kind == TY_ARRAY)
		die_at(line, "invalid assignment target");
	advance();
	n = new_node(N_ASSIGN, line);
	n->lhs = lhs;
	n->rhs = decay(assign());
	if (!is_scalar(n->rhs->ty))
		die_at(line, "invalid assignment value");
	n->ty = lhs->ty;
	return n;
}

static struct node *expr(void)
{
	return assign();
}

static struct node *cond_expr(void)
{
	struct node *n;

	n = decay(expr());
	if (!is_scalar(n->ty))
		die_at(n->line, "scalar value required");
	return n;
}

static struct node *block(void)
{
	struct node *n;
	struct node head;
	struct node *tail;
	struct sym *saved;
	struct sym *saved_start;

	n = new_node(N_BLOCK, cur->line);
	cur++;
	saved = syms;
	saved_start = scope_start;
	scope_start = syms;
	head.next = NULL;
	tail = &head;
	while (!accept(T_RBRACE)) {
		if (cur->kind == T_EOF)
			die_at(cur->line, "expected '}'");
		tail->next = stmt();
		tail = tail->next;
	}
	syms = saved;
	scope_start = saved_start;
	n->body = head.next;
	return n;
}

static struct node *local_decl(void)
{
	struct node *blk;
	struct node *n;
	struct node head;
	struct node *t;
	struct sym *s;
	struct type *base;
	struct type *ty;
	char *name;
	int line;

	line = cur->line;
	base = specifiers();
	if (!base)
		die_at(line, "expected type");
	blk = new_node(N_BLOCK, line);
	head.next = NULL;
	t = &head;
	if (accept(T_SEMI))
		return blk;
	for (;;) {
		ty = declarator(base, &name);
		if (!name)
			die_at(line, "expected variable name");
		if (ty->kind == TY_VOID)
			die_at(line, "variable '%s' has type void", name);
		if (ty->kind == TY_ARRAY && ty->len < 0)
			die_at(line, "array size missing for '%s'", name);
		s = add_sym(name, S_LOCAL, line, alloc_local(ty), ty);
		if (accept(T_ASSIGN)) {
			if (ty->kind == TY_ARRAY)
				die_at(line, "array initializers need M8");
			n = new_node(N_DECL, line);
			n->offset = s->offset;
			n->ty = ty;
			n->rhs = decay(assign());
			if (!is_scalar(n->rhs->ty))
				die_at(line, "invalid initializer");
			t->next = n;
			t = n;
		}
		if (!accept(T_COMMA))
			break;
	}
	expect(T_SEMI, "';'");
	blk->body = head.next;
	return blk;
}

static struct node *stmt(void)
{
	struct node *n;

	if (cur->kind == T_LBRACE)
		return block();
	if (accept(T_SEMI)) {
		n = new_node(N_BLOCK, cur->line);
		return n;
	}
	if (accept(T_KW_IF)) {
		n = new_node(N_IF, cur->line);
		expect(T_LPAREN, "'('");
		n->lhs = cond_expr();
		expect(T_RPAREN, "')'");
		n->rhs = stmt();
		if (accept(T_KW_ELSE))
			n->body = stmt();
		return n;
	}
	if (accept(T_KW_WHILE)) {
		n = new_node(N_WHILE, cur->line);
		expect(T_LPAREN, "'('");
		n->lhs = cond_expr();
		expect(T_RPAREN, "')'");
		brk_depth++;
		cont_depth++;
		n->rhs = stmt();
		brk_depth--;
		cont_depth--;
		return n;
	}
	if (accept(T_KW_DO)) {
		n = new_node(N_DO, cur->line);
		brk_depth++;
		cont_depth++;
		n->rhs = stmt();
		brk_depth--;
		cont_depth--;
		expect(T_KW_WHILE, "'while'");
		expect(T_LPAREN, "'('");
		n->lhs = cond_expr();
		expect(T_RPAREN, "')'");
		expect(T_SEMI, "';'");
		return n;
	}
	if (accept(T_KW_FOR)) {
		n = new_node(N_FOR, cur->line);
		expect(T_LPAREN, "'('");
		if (!accept(T_SEMI)) {
			n->init = expr();
			expect(T_SEMI, "';'");
		}
		if (!accept(T_SEMI)) {
			n->lhs = cond_expr();
			expect(T_SEMI, "';'");
		}
		if (!accept(T_RPAREN)) {
			n->step = expr();
			expect(T_RPAREN, "')'");
		}
		brk_depth++;
		cont_depth++;
		n->rhs = stmt();
		brk_depth--;
		cont_depth--;
		return n;
	}
	if (cur->kind == T_KW_BREAK || cur->kind == T_KW_CONTINUE) {
		if (cur->kind == T_KW_BREAK && !brk_depth)
			die_at(cur->line, "break outside loop");
		if (cur->kind == T_KW_CONTINUE && !cont_depth)
			die_at(cur->line, "continue outside loop");
		n = new_node(cur->kind == T_KW_BREAK ? N_BREAK : N_CONTINUE,
			     cur->line);
		cur++;
		expect(T_SEMI, "';'");
		return n;
	}
	if (accept(T_KW_RETURN)) {
		n = new_node(N_RETURN, cur->line);
		if (cur->kind != T_SEMI) {
			n->lhs = decay(expr());
			if (!is_scalar(n->lhs->ty))
				die_at(n->line, "invalid return value");
		}
		expect(T_SEMI, "';'");
		return n;
	}
	if (token_is_type(cur))
		return local_decl();

	n = new_node(N_EXPR_STMT, cur->line);
	n->lhs = expr();
	expect(T_SEMI, "';'");
	return n;
}

static struct node *function(void)
{
	struct node *fn;
	struct node *p;
	struct node phead;
	struct node *pt;
	struct node head;
	struct node *tail;
	struct sym *s;
	struct type *base;
	struct type *ret;
	struct type *pty;
	char *name;
	char *pname;
	struct sym *gsave;
	int nparams;
	int line;

	line = cur->line;
	base = specifiers();
	if (!base)
		die_at(line, "expected type");
	ret = declarator(base, &name);
	if (!name)
		die_at(line, "expected function name");
	if (ret->kind == TY_ARRAY)
		die_at(line, "function cannot return an array");
	fn = new_node(N_FUNC, line);
	fn->name = name;
	fn->ty = ret;
	gsave = syms;
	scope_start = syms;
	frame = 0;
	brk_depth = 0;
	cont_depth = 0;
	expect(T_LPAREN, "'('");
	phead.next = NULL;
	pt = &phead;
	nparams = 0;
	if (cur->kind == T_RPAREN) {
		nparams = -1;
		advance();
	} else if (cur->kind == T_KW_VOID && cur[1].kind == T_RPAREN) {
		advance();
		advance();
	} else {
		for (;;) {
			base = specifiers();
			if (!base)
				die_at(cur->line, "expected parameter type");
			pty = declarator(base, &pname);
			if (!pname)
				die_at(cur->line, "parameter name omitted");
			if (pty->kind == TY_ARRAY)
				pty = ptr_to(pty->base);
			if (pty->kind == TY_VOID)
				die_at(cur->line, "parameter has type void");
			p = new_node(N_DECL, cur->line);
			if (tg->bits == 32) {
				p->offset = 8 + 4 * nparams;
			} else if (nparams < 6) {
				frame = align_to(frame + 8, 8);
				p->offset = -frame;
			} else {
				p->offset = 16 + 8 * (nparams - 6);
			}
			p->ty = pty;
			s = add_sym(pname, S_LOCAL, cur->line, p->offset, pty);
			(void)s;
			pt->next = p;
			pt = p;
			nparams++;
			if (!accept(T_COMMA))
				break;
		}
		expect(T_RPAREN, "')'");
	}
	add_func(name, ret, nparams);
	if (accept(T_SEMI)) {
		syms = gsave;
		return NULL;
	}
	if (cur->kind != T_LBRACE)
		die_at(cur->line, "expected '{'");
	head.next = NULL;
	tail = &head;
	cur++;
	while (!accept(T_RBRACE)) {
		if (cur->kind == T_EOF)
			die_at(cur->line, "expected '}'");
		tail->next = stmt();
		tail = tail->next;
	}
	fn->body = head.next;
	fn->lhs = phead.next;
	fn->ival = nparams < 0 ? 0 : nparams;
	fn->offset = (frame + 15) & ~15;
	syms = gsave;
	scope_start = NULL;
	return fn;
}

struct node *parse_unit(struct token *toks)
{
	struct node head;
	struct node *tail;
	struct node *n;
	struct token *saved;
	struct type *base;
	struct type *ty;
	char *name;
	int line;
	int storage;

	cur = toks;
	head.next = NULL;
	tail = &head;
	while (cur->kind != T_EOF) {
		saved = cur;
		line = cur->line;
		storage = 0;
		if (accept(T_KW_STATIC))
			storage |= 1;
		else if (accept(T_KW_EXTERN))
			storage |= 2;

		base = specifiers();
		if (!base)
			die_at(line, "expected type");
		ty = declarator(base, &name);
		if (!name)
			die_at(line, "expected identifier");

		if (cur->kind == T_LPAREN) {
			cur = saved;
			n = function();
			if (n) {
				tail->next = n;
				tail = tail->next;
			}
		} else {
			cur = saved;
			if (accept(T_KW_STATIC))
				storage |= 1;
			else if (accept(T_KW_EXTERN))
				storage |= 2;
			base = specifiers();
			ty = declarator(base, &name);
			global_var(name, ty, storage, line);
			expect(T_SEMI, "';'");
		}
	}
	if (!head.next && !g_globals)
		die_at(cur->line, "empty translation unit");
	return head.next;
}