CC ?= cc
CFLAGS ?= -O2 -std=c99 -Wall -Wextra

all: b basm

b: b.c bcli.c b.h
	$(CC) $(CFLAGS) -o b b.c bcli.c

basm: b.c basm.c b.h
	$(CC) $(CFLAGS) -o basm b.c basm.c

clean:
	rm -f b basm
