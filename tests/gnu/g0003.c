int printf(const char *, ...);
struct S { char c; int i; struct { long a; short b; } in; };
char buf[8];
int main(void)
{
	int x = 5;
	char src[4] = "abc";
	__builtin_memcpy(buf, src, 4);
	printf("%d %d %d\n", __builtin_expect(x > 3, 1), __builtin_constant_p(7), __builtin_constant_p(x));
	printf("%d %d\n", __builtin_types_compatible_p(int, int), __builtin_types_compatible_p(int, long));
	printf("%d %d %s\n", (int)__builtin_offsetof(struct S, i), (int)__builtin_offsetof(struct S, in.b), buf);
	printf("%d\n", (int)__builtin_strlen("hello"));
	if (x > 100)
		__builtin_unreachable();
	return 0;
}
