int printf(const char *, ...);
static int counter __attribute__((section(".mydata"), aligned(64))) = 5;
int zeroed __attribute__((section(".bss.zz")));
static void __attribute__((constructor)) init(void) { counter += 10; printf("ctor\n"); }
static void __attribute__((destructor)) fini(void) { printf("dtor\n"); }
static int __attribute__((used)) unref(void) { return 42; }
__attribute__((section(".text.hot"))) int hot(int x) { return x * 2; }
int main(void)
{
	printf("%d %d %d %d\n", counter, (int)((long)&counter % 64), zeroed, hot(21));
	return 0;
}
