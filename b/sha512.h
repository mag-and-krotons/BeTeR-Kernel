/* SHA-512 (FIPS 180-4), written from the standard; constants generated from their definition. */
#ifndef SHA512_H
#define SHA512_H
#include <stdint.h>
void sha512(const uint8_t *m, uint64_t n, uint8_t out[64]);
#endif
