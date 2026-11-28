#define _POSIX_C_SOURCE 200809L
#include "b.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

uint64_t b_acts = 0, b_closures = 0;

void b_shape(int o, int *a, int *b) {
    int k = 0; *a = *b = 0;
    for (int x = 0; x <= 4; x++) for (int y = 0; y <= 4; y++) { if (!x && !y) continue; if (k++ == o) { *a = x; *b = y; return; } }
}
uint64_t b_key(const uint8_t *s, uint64_t n, uint64_t t, int a, int b) {
    uint64_t before = 0, after = 0;
    for (int d = 1; d <= a; d++) before = before << 8 | s[(t + n - (uint64_t)d) % n];
    for (int d = 1; d <= b; d++) after = after << 8 | s[(t + (uint64_t)d) % n];
    return before << 32 | after;
}

typedef struct { uint64_t k; uint64_t s; } pair;
static int paircmp(const void *x, const void *y) {
    const pair *p = x, *q = y;
    return p->k < q->k ? -1 : p->k > q->k ? 1 : (p->s < q->s ? -1 : p->s > q->s);
}
/* a table from sorted, distinct (view, symbol) pairs */
static int from_pairs(const pair *p, uint64_t m, b_table *T) {
    uint64_t u = 0; for (uint64_t i = 0; i < m; i++) if (!i || p[i].k != p[i - 1].k) u++;
    T->n = u; T->ns = m;
    T->k = malloc((u ? u : 1) * 8); T->off = malloc((u + 1) * 4); T->s = malloc(m ? m : 1);
    if (!T->k || !T->off || !T->s) return -1;
    uint64_t j = 0;
    for (uint64_t i = 0; i < m; i++) {
        if (!i || p[i].k != p[i - 1].k) { T->k[j] = p[i].k; T->off[j] = (uint32_t)i; j++; }
        T->s[i] = (uint8_t)p[i].s;
    }
    T->off[u] = (uint32_t)m; return 0;
}

int b_build(const uint8_t *s, uint64_t n, b_whole *W) {
    memset(W, 0, sizeof *W);
    uint8_t seen[256] = { 0 };
    for (uint64_t t = 0; t < n; t++) if (!seen[s[t]]) { seen[s[t]] = 1; W->first[W->nmet++] = s[t]; }
    pair *p = malloc(n * sizeof *p); if (!p) return -1;
    for (int o = 0; o < B_SHAPES; o++) {
        int a, b; b_shape(o, &a, &b);
        for (uint64_t t = 0; t < n; t++) { p[t].k = b_key(s, n, t, a, b); p[t].s = s[t]; }
        qsort(p, n, sizeof *p, paircmp);
        uint64_t m = 0; for (uint64_t t = 0; t < n; t++) if (!t || paircmp(&p[t], &p[t - 1])) p[m++] = p[t];
        if (from_pairs(p, m, &W->t[o])) return -1;
    }
    free(p); return 0;
}

static const char MAGIC[8] = { 'B', 'W', 'H', 'O', 'L', 'E', '5', 0 };
#define HDR ((270 + 16 * B_SHAPES + 7) / 8 * 8)
int b_save(const b_whole *W, const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) return -1;
    uint32_t sh = B_SHAPES; fwrite(MAGIC, 1, 8, f); fwrite(&sh, 4, 1, f);
    fwrite(&W->nmet, 2, 1, f); fwrite(W->first, 1, 256, f);
    for (int o = 0; o < B_SHAPES; o++) { fwrite(&W->t[o].n, 8, 1, f); fwrite(&W->t[o].ns, 8, 1, f); }
    static const uint8_t z0[8] = { 0 }; fwrite(z0, 1, HDR - (270 + 16 * B_SHAPES), f);              /* tables start 8-aligned */
    for (int o = 0; o < B_SHAPES; o++) {
        const b_table *T = &W->t[o];
        fwrite(T->k, 8, T->n, f); fwrite(T->off, 4, T->n + 1, f); fwrite(T->s, 1, T->ns, f);
        static const uint8_t z[8] = { 0 }; size_t pad = (8 - ((T->n + 1) * 4 + T->ns) % 8) % 8; fwrite(z, 1, pad, f);
    }
    return fclose(f);
}
int b_open(b_whole *W, const char *path) {
    memset(W, 0, sizeof *W);
    int fd = open(path, O_RDONLY); if (fd < 0) return -1;
    struct stat st; if (fstat(fd, &st)) { close(fd); return -1; }
    char *c = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); close(fd);
    if (c == MAP_FAILED) return -1;
    if (memcmp(c, MAGIC, 8) || *(uint32_t *)(c + 8) != B_SHAPES) { munmap(c, (size_t)st.st_size); return -2; }
    memcpy(&W->nmet, c + 12, 2); memcpy(W->first, c + 14, 256);
    char *p = c + 270;
    for (int o = 0; o < B_SHAPES; o++) { memcpy(&W->t[o].n, p, 8); memcpy(&W->t[o].ns, p + 8, 8); p += 16; }
    p = c + HDR;
    for (int o = 0; o < B_SHAPES; o++) {
        b_table *T = &W->t[o];
        T->k = (uint64_t *)p; p += T->n * 8; T->off = (uint32_t *)p; p += (T->n + 1) * 4; T->s = (uint8_t *)p; p += T->ns;
        p += (8 - ((T->n + 1) * 4 + T->ns) % 8) % 8;
    }
    W->map = c; W->maplen = (size_t)st.st_size; return 0;
}
static void meet_order(const b_whole *A, const b_whole *B, b_whole *out) {
    uint8_t seen[256] = { 0 }; out->nmet = 0;
    for (int i = 0; i < A->nmet; i++) { seen[A->first[i]] = 1; out->first[out->nmet++] = A->first[i]; }
    for (int i = 0; i < B->nmet; i++) if (!seen[B->first[i]]) { seen[B->first[i]] = 1; out->first[out->nmet++] = B->first[i]; }
}
/* walk two tables' (view, symbol) pairs in order; keep = 0: union, keep = 1: in A and not in B */
static int combine(const b_table *A, const b_table *B, int only_a, b_table *out) {
    pair *p = malloc((A->ns + B->ns + 1) * sizeof *p); if (!p) return -1;
    uint64_t m = 0, i = 0, j = 0, ia = 0, ib = 0;
    while (i < A->ns || j < B->ns) {
        while (ia + 1 <= A->n && A->off[ia + 1] <= i) ia++;
        while (ib + 1 <= B->n && B->off[ib + 1] <= j) ib++;
        pair x = { 0, 0 }, y = { 0, 0 };
        if (i < A->ns) { x.k = A->k[ia]; x.s = A->s[i]; }
        if (j < B->ns) { y.k = B->k[ib]; y.s = B->s[j]; }
        int c = i == A->ns ? 1 : j == B->ns ? -1 : paircmp(&x, &y);
        if (c < 0) { p[m++] = x; i++; }
        else if (c > 0) { if (!only_a) p[m++] = y; j++; }
        else { if (!only_a) p[m++] = x; i++; j++; }
    }
    int rc = from_pairs(p, m, out); free(p); return rc;
}
int b_merge(const b_whole *A, const b_whole *B, b_whole *out) {
    memset(out, 0, sizeof *out); meet_order(A, B, out);
    for (int o = 0; o < B_SHAPES; o++) if (combine(&A->t[o], &B->t[o], 0, &out->t[o])) return -1;
    return 0;
}
int b_diff(const b_whole *A, const b_whole *B, b_whole *out) {
    memset(out, 0, sizeof *out); meet_order(A, A, out);
    for (int o = 0; o < B_SHAPES; o++) if (combine(&A->t[o], &B->t[o], 1, &out->t[o])) return -1;
    return 0;
}
static uint64_t fnv(uint64_t h, const void *v, uint64_t len) {
    const unsigned char *c = v; for (uint64_t i = 0; i < len; i++) { h ^= c[i]; h *= 1099511628211ULL; } return h;
}
uint64_t b_hash(const b_whole *W) {
    uint64_t h = 1469598103934665603ULL;
    for (int o = 0; o < B_SHAPES; o++) {
        const b_table *T = &W->t[o];
        h = fnv(h, &T->n, 8); h = fnv(h, &T->ns, 8); h = fnv(h, T->k, T->n * 8); h = fnv(h, T->off, (T->n + 1) * 4); h = fnv(h, T->s, T->ns);
    }
    return h;
}
uint64_t b_size(const b_whole *W) {
    uint64_t s = HDR;
    for (int o = 0; o < B_SHAPES; o++) { const b_table *T = &W->t[o]; uint64_t x = (T->n + 1) * 4 + T->ns; s += T->n * 8 + x + (8 - x % 8) % 8; }
    return s;
}
uint64_t b_views(const b_whole *W) { uint64_t v = 0; for (int o = 0; o < B_SHAPES; o++) v += W->t[o].n; return v; }
void b_free(b_whole *W) {
    if (W->map) munmap(W->map, W->maplen);
    else for (int o = 0; o < B_SHAPES; o++) { free(W->t[o].k); free(W->t[o].off); free(W->t[o].s); }
    memset(W, 0, sizeof *W);
}
void b_read(const b_whole *W, const uint8_t *s, uint64_t n, uint64_t t, uint8_t sig[256]) {
    memset(sig, 0, 256);
    for (int o = 0; o < B_SHAPES; o++) {
        int a, b; b_shape(o, &a, &b);
        const b_table *T = &W->t[o]; uint64_t k = b_key(s, n, t, a, b), lo = 0, hi = T->n; b_acts++;
        while (lo < hi) {
            uint64_t mid = lo + (hi - lo) / 2;
            if (T->k[mid] == k) { b_closures++; for (uint32_t i = T->off[mid]; i < T->off[mid + 1]; i++) sig[T->s[i]]++; break; }
            if (T->k[mid] < k) lo = mid + 1; else hi = mid;
        }
    }
}
