CC = cc
CFLAGS = -std=c89 -pedantic -Wall -Wextra -g
CC1SRC = $(wildcard src/*.c)
CC1OBJ = $(CC1SRC:.c=.o)

all: nircc

nircc: $(CC1OBJ)
	$(CC) -o $@ $(CC1OBJ)

$(CC1OBJ): src/cc.h

clean:
	rm -f src/*.o nircc

test: all
	BITS=64 sh tests/run.sh
	BITS=32 sh tests/run.sh

.PHONY: all clean test