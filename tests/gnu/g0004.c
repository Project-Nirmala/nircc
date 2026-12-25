int printf(const char *, ...);
struct __attribute__((packed)) P { char c; int i; short s; };
struct Q { char c; int i; } __attribute__((packed));
struct A { char c; } __attribute__((aligned(16)));
struct M { char c; int x __attribute__((aligned(8))); };
union __attribute__((packed)) U { char c; int i; };
int main(void)
{
	printf("%d %d %d %d %d %d\n", (int)sizeof(struct P), (int)sizeof(struct Q), (int)sizeof(struct A), (int)sizeof(struct M), (int)sizeof(union U), (int)__alignof__(struct A));
	return 0;
}
