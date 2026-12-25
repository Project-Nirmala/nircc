int printf(const char *, ...);

__asm__(".text\n.globl asm_add\nasm_add:\n\tleaq (%rdi,%rsi), %rax\n\tret\n");
int asm_add(int, int);

static inline long sys_write(int fd, const void *buf, unsigned long n)
{
	long ret;
	__asm__ volatile ("syscall" : "=a"(ret) : "0"(1L), "D"((long)fd), "S"(buf), "d"(n) : "rcx", "r11", "memory");
	return ret;
}

static int twice(int v)
{
	int r;
	asm("leal (%1,%1), %0" : "=r"(r) : "r"(v));
	return r;
}

int main(void)
{
	int a = 5, b = 7, c, x, m, arr[2];
	int *p = arr;
	char ch = 'a';
	long l = 1L << 40;
	unsigned eax, ebx, ecx, edx;
	unsigned short sh = 10;

	__asm__("movl %1, %0\n\taddl %2, %0" : "=r"(c) : "r"(a), "r"(b));
	printf("add %d\n", c);
	x = 10;
	asm("addl $5, %0" : "+r"(x));
	printf("rw %d\n", x);
	m = 3;
	asm("incl %0" : "+m"(m));
	printf("mem %d\n", m);
	asm("addl %1, %0" : "+r"(x) : "i"(100));
	printf("imm %d\n", x);
	asm("leal (%[a],%[b],2), %[out]" : [out]"=r"(c) : [a]"r"(a), [b]"r"(b));
	printf("named %d\n", c);
	asm("addb $1, %0" : "+q"(ch));
	printf("byte %c\n", ch);
	asm("shlq $1, %0" : "+r"(l));
	printf("quad %ld\n", l);
	asm("addw $5, %0" : "+r"(sh));
	printf("word %d\n", sh);
	asm("addl %2, %0" : "=r"(c) : "0"(a), "r"(b));
	printf("match %d\n", c);
	sys_write(1, "hello\n", 6);
	asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "0"(0));
	printf("cpuid %d\n", eax > 0);
	asm volatile("movq $1, %%r12" ::: "r12");
	x = 3;
	asm("1: decl %0\n\tjnz 1b" : "+r"(x));
	printf("loop %d\n", x);
	asm("movl $42, %0" : "=m"(*p));
	asm("movl $43, %0" : "=r"(*(p + 1)));
	printf("ptr %d %d\n", arr[0], arr[1]);
	printf("call %d %d\n", asm_add(20, 22), twice(twice(4)));
	asm volatile("" ::: "memory");
	asm("nop");
	printf("%d\n", 1);
	return 0;
}
