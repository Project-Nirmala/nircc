#include "cc.h"

int main(int argc, char **argv)
{
	const char *in;
	const char *outpath;
	struct token *toks;
	struct node *unit;
	char *src;
	FILE *out;
	int bits;
	int i;

	in = NULL;
	outpath = NULL;
	bits = host_bits();
	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-o") == 0 && i + 1 < argc)
			outpath = argv[++i];
		else if (strcmp(argv[i], "-m32") == 0)
			bits = 32;
		else if (strcmp(argv[i], "-m64") == 0)
			bits = 64;
		else
			in = argv[i];
	}
	if (!in) {
		fprintf(stderr, "usage: nircc [-m32|-m64] [-o out.s] file.c\n");
		return 1;
	}
	target_set(bits);
	types_init();
	cur_file = in;
	src = read_file(in);
	toks = lex_all(src);
	unit = parse_unit(toks);
	out = stdout;
	if (outpath) {
		out = fopen(outpath, "w");
		if (!out)
			die("cannot write '%s'", outpath);
	}
	gen_unit(unit, out);
	if (out != stdout)
		fclose(out);
	free(src);
	return 0;
}
