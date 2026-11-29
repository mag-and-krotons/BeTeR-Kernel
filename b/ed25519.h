/* Ed25519 (RFC 8032), written from the specification. The curve's constants (d, the square root of -1, the base point
   with y = 4/5) are computed from their definitions when first used. */
#ifndef ED25519_H
#define ED25519_H
#include <stdint.h>
void ed25519_public(uint8_t pk[32], const uint8_t seed[32]);
void ed25519_sign(uint8_t sig[64], const uint8_t *m, uint64_t n, const uint8_t seed[32], const uint8_t pk[32]);
int  ed25519_verify(const uint8_t sig[64], const uint8_t *m, uint64_t n, const uint8_t pk[32]);   /* 1: valid */
#endif
