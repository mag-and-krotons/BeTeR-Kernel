#define _POSIX_C_SOURCE 200809L
#include "bmed.h"
#include <stdlib.h>
#include <string.h>
int b_cond_parse(const char *s, b_cond *c) {
    c->peak = !strncmp(s, "peak", 4); if (!c->peak && strncmp(s, "among", 5)) return -1;
    const char *p = strchr(s, ':'); c->k = p ? atoi(p + 1) : 1; if (c->k < 1) c->k = 1; return 0;
}
static int holds(const uint8_t sig[256], int x, b_cond c) {
    if (sig[x] < c.k) return 0;
    if (!c.peak) return 1;
    for (int i = 0; i < 256; i++) if (sig[i] > sig[x]) return 0;
    return 1;
}
void b_mediate(const b_whole *X, b_cond cx, const b_whole *Y, b_cond cy, const uint8_t *m, uint64_t n, uint8_t *v) {
    uint8_t sx[256], sy[256];
    for (uint64_t t = 0; t < n; t++) {
        b_read(X, m, n, t, sx); b_read(Y, m, n, t, sy);
        v[t] = (uint8_t)(holds(sx, m[t], cx) | holds(sy, m[t], cy) << 1);
    }
}
