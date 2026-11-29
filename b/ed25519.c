#include "ed25519.h"
#include "sha512.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
static uint8_t *malloc_or_die(uint64_t n) { uint8_t *p = malloc(n ? n : 1); if (!p) { fprintf(stderr, "out of memory\n"); exit(1); } return p; }

/* ---- the field: integers modulo p = 2^255 - 19, as sixteen 16-bit limbs ---- */
typedef int64_t fe[16];
static void fe_set(fe o, int64_t v) { memset(o, 0, sizeof(fe)); o[0] = v; }
static void fe_carry(fe o) {
    for (int i = 0; i < 16; i++) {
        int64_t c = o[i] >> 16; o[i] -= c * 65536;
        if (i < 15) o[i + 1] += c; else o[0] += 38 * c;       /* 2^256 = 38 (mod p) */
    }
}
static void fe_add(fe o, const fe a, const fe b) { for (int i = 0; i < 16; i++) o[i] = a[i] + b[i]; }
static void fe_sub(fe o, const fe a, const fe b) { for (int i = 0; i < 16; i++) o[i] = a[i] - b[i]; }
static void fe_mul(fe o, const fe a, const fe b) {
    int64_t t[31] = { 0 };
    for (int i = 0; i < 16; i++) for (int j = 0; j < 16; j++) t[i + j] += a[i] * b[j];
    for (int i = 0; i < 15; i++) t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; i++) o[i] = t[i];
    fe_carry(o); fe_carry(o);
}
static void fe_pow(fe o, const fe a, const uint8_t e[32]) {   /* a^e, e little-endian */
    fe r, x; memcpy(x, a, sizeof(fe)); fe_set(r, 1);
    for (int i = 255; i >= 0; i--) { fe_mul(r, r, r); if (e[i / 8] >> (i & 7) & 1) fe_mul(r, r, x); }
    memcpy(o, r, sizeof(fe));
}
static const uint8_t P_MINUS_2[32] = { 0xeb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f };      /* 2^255 - 21 */
static const uint8_t P_MINUS_5_OVER_8[32] = { 0xfd, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x0f };      /* 2^252 - 3 */
static const uint8_t P_MINUS_1_OVER_4[32] = { 0xfb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f };      /* 2^253 - 5 */
static void fe_inv(fe o, const fe a) { fe_pow(o, a, P_MINUS_2); }
static void fe_pack(uint8_t out[32], const fe n) {
    fe t; memcpy(t, n, sizeof(fe)); fe_carry(t); fe_carry(t); fe_carry(t);
    for (int k = 0; k < 2; k++) {                             /* subtract p while it fits */
        fe m; m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; i++) { m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1); m[i - 1] &= 0xffff; }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1); int borrow = (m[15] >> 16) & 1; m[14] &= 0xffff;
        if (!borrow) memcpy(t, m, sizeof(fe));
    }
    for (int i = 0; i < 16; i++) { out[2 * i] = (uint8_t)(t[i] & 0xff); out[2 * i + 1] = (uint8_t)(t[i] >> 8); }
}
static void fe_unpack(fe o, const uint8_t in[32]) { for (int i = 0; i < 16; i++) o[i] = in[2 * i] + ((int64_t)in[2 * i + 1] << 8); o[15] &= 0x7fff; }
static int fe_eq(const fe a, const fe b) { uint8_t x[32], y[32]; fe_pack(x, a); fe_pack(y, b); return !memcmp(x, y, 32); }
static int fe_parity(const fe a) { uint8_t x[32]; fe_pack(x, a); return x[0] & 1; }

/* ---- the curve: -x^2 + y^2 = 1 + d x^2 y^2, points in extended coordinates ---- */
typedef struct { fe X, Y, Z, T; } ge;
static fe D, D2, SQRTM1; static ge B; static int ready = 0;
static void ge_add(ge *p, const ge *q) {
    fe a, b, c, d, t, e, f, g, h;
    fe_sub(a, p->Y, p->X); fe_sub(t, q->Y, q->X); fe_mul(a, a, t);
    fe_add(b, p->X, p->Y); fe_add(t, q->X, q->Y); fe_mul(b, b, t);
    fe_mul(c, p->T, q->T); fe_mul(c, c, D2);
    fe_mul(d, p->Z, q->Z); fe_add(d, d, d);
    fe_sub(e, b, a); fe_sub(f, d, c); fe_add(g, d, c); fe_add(h, b, a);
    fe_mul(p->X, e, f); fe_mul(p->Y, h, g); fe_mul(p->Z, g, f); fe_mul(p->T, e, h);
}
static void ge_cswap(ge *p, ge *q, int b) {                  /* swap when b = 1, the same work either way */
    int64_t mask = -(int64_t)b; fe *P[4] = { &p->X, &p->Y, &p->Z, &p->T }, *Q[4] = { &q->X, &q->Y, &q->Z, &q->T };
    for (int k = 0; k < 4; k++) for (int i = 0; i < 16; i++) { int64_t t = mask & ((*P[k])[i] ^ (*Q[k])[i]); (*P[k])[i] ^= t; (*Q[k])[i] ^= t; }
}
static void ge_mul(ge *out, const ge *base, const uint8_t s[32]) {       /* s times base, by a ladder */
    ge p, q = *base; fe_set(p.X, 0); fe_set(p.Y, 1); fe_set(p.Z, 1); fe_set(p.T, 0);
    for (int i = 255; i >= 0; i--) { int b = (s[i / 8] >> (i & 7)) & 1; ge_cswap(&p, &q, b); ge_add(&q, &p); ge_add(&p, &p); ge_cswap(&p, &q, b); }
    *out = p;
}
static void ge_pack(uint8_t out[32], const ge *p) {
    fe zi, x, y; fe_inv(zi, p->Z); fe_mul(x, p->X, zi); fe_mul(y, p->Y, zi);
    fe_pack(out, y); out[31] ^= (uint8_t)(fe_parity(x) << 7);
}
static int ge_unpack(ge *p, const uint8_t in[32]) {           /* RFC 8032, 5.1.3 */
    fe y, u, v, v3, v7, x, chk, one; int sign = in[31] >> 7; fe_set(one, 1);
    fe_unpack(y, in); fe_mul(u, y, y); fe_mul(v, u, D); fe_sub(u, u, one); fe_add(v, v, one);    /* u = y^2 - 1, v = d y^2 + 1 */
    fe_mul(v3, v, v); fe_mul(v3, v3, v); fe_mul(v7, v3, v3); fe_mul(v7, v7, v);
    fe_mul(x, u, v7); fe_pow(x, x, P_MINUS_5_OVER_8); fe_mul(x, x, v3); fe_mul(x, x, u);
    fe_mul(chk, x, x); fe_mul(chk, chk, v);
    if (!fe_eq(chk, u)) { fe nu, zero; fe_set(zero, 0); fe_sub(nu, zero, u); if (!fe_eq(chk, nu)) return -1; fe_mul(x, x, SQRTM1); }
    fe zero; fe_set(zero, 0);
    if (fe_eq(x, zero) && sign) return -1;
    if (fe_parity(x) != sign) fe_sub(x, zero, x);
    memcpy(p->X, x, sizeof(fe)); memcpy(p->Y, y, sizeof(fe)); fe_set(p->Z, 1); fe_mul(p->T, x, y);
    return 0;
}
static void init(void) {
    if (ready) return;
    fe a, b, zero; fe_set(zero, 0);
    fe_set(a, 121665); fe_sub(a, zero, a); fe_set(b, 121666); fe_inv(b, b); fe_mul(D, a, b);     /* d = -121665/121666 */
    fe_add(D2, D, D);
    fe_set(a, 2); fe_pow(SQRTM1, a, P_MINUS_1_OVER_4);                                         /* 2^((p-1)/4) */
    fe y; fe_set(a, 4); fe_set(b, 5); fe_inv(b, b); fe_mul(y, a, b);                           /* the base point: y = 4/5 */
    uint8_t enc[32]; fe_pack(enc, y); ge_unpack(&B, enc);                                       /* and x even */
    ready = 1;
}

/* ---- scalars modulo L = 2^252 + 27742317777372353535851937790883648493 ---- */
static const int64_t L[32] = { 0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10 };
static void modL(uint8_t r[32], int64_t x[64]) {
    for (int i = 63; i >= 32; i--) {
        int64_t carry = 0; int j;
        for (j = i - 32; j < i - 12; j++) { x[j] += carry - 16 * x[i] * L[j - (i - 32)]; carry = (x[j] + 128) >> 8; x[j] -= carry * 256; }
        x[j] += carry; x[i] = 0;
    }
    int64_t carry = 0;
    for (int j = 0; j < 32; j++) { x[j] += carry - (x[31] >> 4) * L[j]; carry = x[j] >> 8; x[j] &= 255; }
    for (int j = 0; j < 32; j++) x[j] -= carry * L[j];
    for (int i = 0; i < 32; i++) { x[i + 1] += x[i] >> 8; r[i] = (uint8_t)(x[i] & 255); }
}
static void reduce64(uint8_t r[32], const uint8_t h[64]) { int64_t x[64]; for (int i = 0; i < 64; i++) x[i] = h[i]; modL(r, x); }
static int below_L(const uint8_t s[32]) { for (int i = 31; i >= 0; i--) { if (s[i] < L[i]) return 1; if (s[i] > L[i]) return 0; } return 0; }

static void expand(uint8_t a[32], uint8_t prefix[32], const uint8_t seed[32]) {
    uint8_t h[64]; sha512(seed, 32, h); memcpy(a, h, 32); memcpy(prefix, h + 32, 32);
    a[0] &= 248; a[31] &= 127; a[31] |= 64;
}
void ed25519_public(uint8_t pk[32], const uint8_t seed[32]) {
    init(); uint8_t a[32], pre[32]; expand(a, pre, seed); ge A; ge_mul(&A, &B, a); ge_pack(pk, &A);
}
void ed25519_sign(uint8_t sig[64], const uint8_t *m, uint64_t n, const uint8_t seed[32], const uint8_t pk[32]) {
    init(); uint8_t a[32], pre[32], h[64], r[32], k[32]; expand(a, pre, seed);
    /* r = H(prefix || m) */
    { uint64_t len = 32 + n; uint8_t *t = malloc_or_die(len); memcpy(t, pre, 32); memcpy(t + 32, m, n); sha512(t, len, h); free(t); }
    reduce64(r, h); ge R; ge_mul(&R, &B, r); ge_pack(sig, &R);
    /* k = H(R || A || m) */
    { uint64_t len = 64 + n; uint8_t *t = malloc_or_die(len); memcpy(t, sig, 32); memcpy(t + 32, pk, 32); memcpy(t + 64, m, n); sha512(t, len, h); free(t); }
    reduce64(k, h);
    int64_t x[64] = { 0 }; for (int i = 0; i < 32; i++) x[i] = r[i];
    for (int i = 0; i < 32; i++) for (int j = 0; j < 32; j++) x[i + j] += (int64_t)k[i] * a[j];
    modL(sig + 32, x);                                         /* S = r + k a (mod L) */
}
int ed25519_verify(const uint8_t sig[64], const uint8_t *m, uint64_t n, const uint8_t pk[32]) {
    init(); ge A; if (ge_unpack(&A, pk) || !below_L(sig + 32)) return 0;
    uint8_t h[64], k[32];
    { uint64_t len = 64 + n; uint8_t *t = malloc_or_die(len); memcpy(t, sig, 32); memcpy(t + 32, pk, 32); memcpy(t + 64, m, n); sha512(t, len, h); free(t); }
    reduce64(k, h);
    fe zero; fe_set(zero, 0); fe_sub(A.X, zero, A.X); fe_sub(A.T, zero, A.T);          /* -A */
    ge sB, kA; ge_mul(&sB, &B, sig + 32); ge_mul(&kA, &A, k); ge_add(&sB, &kA);         /* S B - k A */
    uint8_t chk[32]; ge_pack(chk, &sB); return !memcmp(chk, sig, 32);                   /* must be R */
}
