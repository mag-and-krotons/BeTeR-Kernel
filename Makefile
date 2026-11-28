CC ?= cc
CFLAGS ?= -O2 -std=c99 -Wall -Wextra

beter: beter.c cli.c beter.h
	$(CC) $(CFLAGS) -o beter beter.c cli.c

clean:
	rm -f beter
