#include "cc.h"

struct type *ty_void;
struct type *ty_char;
struct type *ty_int;
struct type *ty_long;

static struct type *make(enum type_kind kind, int size, int align)
{
	struct type *t;

	t = xalloc(sizeof *t);
	t->kind = kind;
	t->size = size;
	t->align = align;
	return t;
}

void types_init(void)
{
	ty_void = make(TY_VOID, 1, 1);
	ty_char = make(TY_CHAR, 1, 1);
	ty_int = make(TY_INT, 4, 4);
	ty_long = make(TY_LONG, tg->word, tg->word);
}

struct type *ptr_to(struct type *base)
{
	struct type *t;

	t = make(TY_PTR, tg->word, tg->word);
	t->base = base;
	return t;
}

struct type *array_of(struct type *base, long len)
{
	struct type *t;

	t = make(TY_ARRAY, len < 0 ? 0 : base->size * (int)len, base->align);
	t->base = base;
	t->len = len;
	return t;
}

struct type *new_struct(int is_union)
{
	struct type *t;

	t = make(TY_STRUCT, 0, 1);
	t->is_union = is_union;
	return t;
}

int align_to(int n, int a)
{
	return (n + a - 1) / a * a;
}

int is_integer(struct type *t)
{
	return t->kind == TY_CHAR || t->kind == TY_INT || t->kind == TY_LONG;
}

int is_ptr(struct type *t)
{
	return t->kind == TY_PTR;
}

int is_scalar(struct type *t)
{
	return is_integer(t) || is_ptr(t);
}
