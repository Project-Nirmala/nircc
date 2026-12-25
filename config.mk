VERSION = 1

PREFIX = /usr/local
MANPREFIX = $(PREFIX)/share/man

BITS = 64
GCC_COMPAT = 0

COMPAT_0 =
COMPAT_1 = -DNIRCC_GCC_COMPAT

CC = cc
HOSTCC = cc
CPPFLAGS = $(COMPAT_$(GCC_COMPAT))
CFLAGS = -std=c89 -pedantic -Wall -Wextra -Os
DRVFLAGS = -std=c99 -pedantic -Wall -Wextra -Os
LDFLAGS =
