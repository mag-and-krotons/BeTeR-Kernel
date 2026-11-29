/* SHA-256 (FIPS 180-4), written from the standard: names that prove content. */
#ifndef SHA256_H
#define SHA256_H
#include <stdint.h>
#include <stddef.h>
void sha256(const uint8_t *m, uint64_t n, uint8_t out[32]);
void sha256_hex(const uint8_t *m, uint64_t n, char out[65]);
#endif
