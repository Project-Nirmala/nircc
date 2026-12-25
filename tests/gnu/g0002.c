int printf(const char *, ...);
#define MAX(a,b) ({ typeof(a) _a = (a); typeof(b) _b = (b); _a > _b ? _a : _b; })
int f(int x) { return x + 1; }
int main(void)
{
	int a = 3, b = 9;
	typeof(a) c = 4;
	__typeof__(&a) p = &a;
	typeof(int[3]) arr = {1,2,3};
	long l = MAX(a, 100L);
	int v = ({ int t = f(a); t * 2; });
	printf("%d %d %d %ld %d %d\n", MAX(a, b), c, *p, l, v, (int)sizeof(arr));
	printf("%d\n", f(({ int z = 5; z + 1; })));
	({ a = 77; });
	printf("%d\n", a);
	return 0;
}
