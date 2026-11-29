CC ?= cc
CFLAGS ?= -O2 -std=c99 -Wall -Wextra

all: b basm

b: b.c bc.c bnode.c bmed.c sha256.c sha512.c ed25519.c bcli.c b.h bc.h bmed.h sha256.h sha512.h sha512_consts.h ed25519.h
	$(CC) $(CFLAGS) -o b b.c bc.c bnode.c bmed.c sha256.c sha512.c ed25519.c bcli.c -lm

basm: b.c bc.c bmed.c basm.c b.h bc.h bmed.h
	$(CC) $(CFLAGS) -o basm b.c bc.c bmed.c basm.c -lm

clean:
	rm -f b basm
