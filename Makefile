include config.mk

SRC = src/gen.c src/lex.c src/main.c src/parse.c src/peep.c \
      src/pp.c src/target.c src/type.c src/util.c
OBJ = $(SRC:.c=.o)
SELFDIR = build/self

all: nircc cc

.c.o:
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $<

$(OBJ): src/cc.h config.mk

nircc: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $(OBJ)

cc: driver/driver.c config.mk
	$(HOSTCC) $(DRVFLAGS) $(CPPFLAGS) $(LDFLAGS) -o $@ driver/driver.c

clean:
	rm -f nircc cc $(OBJ) nircc-$(VERSION).tar.gz
	rm -rf build

dist: clean
	mkdir -p nircc-$(VERSION)
	cp -R LICENSE Makefile README config.mk nircc.1 driver include src \
		tests tools nircc-$(VERSION)
	tar -cf - nircc-$(VERSION) | gzip > nircc-$(VERSION).tar.gz
	rm -rf nircc-$(VERSION)

install: all
	mkdir -p $(DESTDIR)$(PREFIX)/bin
	mkdir -p $(DESTDIR)$(PREFIX)/lib/nircc
	mkdir -p $(DESTDIR)$(MANPREFIX)/man1
	cp -f nircc cc $(DESTDIR)$(PREFIX)/bin
	chmod 755 $(DESTDIR)$(PREFIX)/bin/nircc $(DESTDIR)$(PREFIX)/bin/cc
	cp -Rf include $(DESTDIR)$(PREFIX)/lib/nircc
	sed "s/VERSION/$(VERSION)/g" < nircc.1 > $(DESTDIR)$(MANPREFIX)/man1/nircc.1
	chmod 644 $(DESTDIR)$(MANPREFIX)/man1/nircc.1

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/nircc $(DESTDIR)$(PREFIX)/bin/cc
	rm -rf $(DESTDIR)$(PREFIX)/lib/nircc
	rm -f $(DESTDIR)$(MANPREFIX)/man1/nircc.1

test: all
	@OPT=-O0 BITS=$(BITS) GCC_COMPAT=$(GCC_COMPAT) sh tests/run.sh all
	@OPT=-O1 BITS=$(BITS) GCC_COMPAT=$(GCC_COMPAT) sh tests/run.sh all

bootstrap: all
	@GCC_COMPAT=$(GCC_COMPAT) BITS=$(BITS) OPT=-O0 sh tools/bootstrap.sh
	@GCC_COMPAT=$(GCC_COMPAT) BITS=$(BITS) OPT=-O1 sh tools/bootstrap.sh

self: all
	mkdir -p $(SELFDIR)
	for f in $(SRC); do \
		obj="$(SELFDIR)/$${f#src/}"; \
		obj="$${obj%.c}.o"; \
		echo "SELF $$f"; \
		./cc $(CPPFLAGS) -c -m$(BITS) -o "$$obj" "$$f" || exit 1; \
	done
	./cc -m$(BITS) -o $(SELFDIR)/nircc $(SELFDIR)/*.o
	@NIRCC=$(SELFDIR)/nircc BITS=$(BITS) GCC_COMPAT=$(GCC_COMPAT) sh tests/run.sh all

check: test self bootstrap

.PHONY: all clean dist install uninstall test bootstrap self check
