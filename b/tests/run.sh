#!/bin/sh
# the standard test vectors: SHA-256 and SHA-512 (FIPS 180-4), Ed25519 (RFC 8032, 7.1)
set -e
cc -O2 -std=c99 -I.. sha256_vectors.c ../sha256.c -o /tmp/v256 && /tmp/v256
cc -O2 -std=c99 -I.. sha512_vectors.c ../sha512.c -o /tmp/v512 && /tmp/v512
cc -O2 -std=c99 -I.. ed25519_vectors.c ../ed25519.c ../sha512.c -o /tmp/ved && /tmp/ved
