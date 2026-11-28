CC ?= cc
CFLAGS ?= -O2 -std=c99 -Wall -Wextra

b: b.c bcli.c b.h
	$(CC) $(CFLAGS) -o b b.c bcli.c

clean:
	rm -f b
