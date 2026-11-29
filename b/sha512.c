#include "sha512.h"
#include <string.h>
#include "sha512_consts.h"
#define R(x, n) (((x) >> (n)) | ((x) << (64 - (n))))
static void block(uint64_t H[8], const uint8_t *p) {
    uint64_t w[80], a, b, c, d, e, f, g, h;
    for (int i = 0; i < 16; i++) { w[i] = 0; for (int k = 0; k < 8; k++) w[i] = w[i] << 8 | p[8 * i + k]; }
    for (int i = 16; i < 80; i++) {
        uint64_t s0 = R(w[i - 15], 1) ^ R(w[i - 15], 8) ^ (w[i - 15] >> 7), s1 = R(w[i - 2], 19) ^ R(w[i - 2], 61) ^ (w[i - 2] >> 6);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = H[0]; b = H[1]; c = H[2]; d = H[3]; e = H[4]; f = H[5]; g = H[6]; h = H[7];
    for (int i = 0; i < 80; i++) {
        uint64_t S1 = R(e, 14) ^ R(e, 18) ^ R(e, 41), ch = (e & f) ^ (~e & g), t1 = h + S1 + ch + K512[i] + w[i];
        uint64_t S0 = R(a, 28) ^ R(a, 34) ^ R(a, 39), mj = (a & b) ^ (a & c) ^ (b & c), t2 = S0 + mj;
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    H[0] += a; H[1] += b; H[2] += c; H[3] += d; H[4] += e; H[5] += f; H[6] += g; H[7] += h;
}
void sha512(const uint8_t *m, uint64_t n, uint8_t out[64]) {
    uint64_t H[8]; memcpy(H, H512, sizeof H);
    uint64_t i = 0; for (; i + 128 <= n; i += 128) block(H, m + i);
    uint8_t last[256] = { 0 }; uint64_t r = n - i; memcpy(last, m + i, r); last[r] = 0x80;
    uint64_t L = r + 1 + 16 <= 128 ? 128 : 256, bits = n * 8;
    for (int k = 0; k < 8; k++) last[L - 1 - k] = (uint8_t)(bits >> (8 * k));     /* the high 64 bits of the length stay 0 */
    block(H, last); if (L == 256) block(H, last + 128);
    for (int k = 0; k < 8; k++) for (int j = 0; j < 8; j++) out[8 * k + j] = (uint8_t)(H[k] >> (56 - 8 * j));
}
