CC ?= cc
CFLAGS ?= -O2 -std=c99 -Wall -Wextra

all: b basm

b: b.c bc.c bnode.c bcli.c b.h bc.h
	$(CC) $(CFLAGS) -o b b.c bc.c bnode.c bcli.c

basm: b.c bc.c basm.c b.h bc.h
	$(CC) $(CFLAGS) -o basm b.c bc.c basm.c

clean:
	rm -f b basm
