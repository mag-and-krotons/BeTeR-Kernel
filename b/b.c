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

int b_build(const uint8_t *s, uint64_t n, b_whole *W) {
    memset(W, 0, sizeof *W);
    uint8_t seen[256] = { 0 };
    for (uint64_t t = 0; t < n; t++) if (!seen[s[t]]) { seen[s[t]] = 1; W->first[W->nmet++] = s[t]; }
    pair *p = malloc(n * sizeof *p); if (!p) return -1;
    for (int o = 0; o < B_SHAPES; o++) {
        int a, b; b_shape(o, &a, &b);
        for (uint64_t t = 0; t < n; t++) { p[t].k = b_key(s, n, t, a, b); p[t].s = s[t]; }
        qsort(p, n, sizeof *p, paircmp);
        uint64_t u = 0; for (uint64_t t = 0; t < n; t++) if (!t || p[t].k != p[t - 1].k) u++;
        b_rec *r = calloc(u ? u : 1, sizeof *r); if (!r) return -1;
        uint64_t j = (uint64_t)-1;
        for (uint64_t t = 0; t < n; t++) {
            if (!t || p[t].k != p[t - 1].k) { j++; r[j].k = p[t].k; }
            r[j].m[p[t].s >> 6] |= 1ULL << (p[t].s & 63);
        }
        W->r[o] = r; W->n[o] = u;
    }
    free(p); return 0;
}

static const char MAGIC[8] = { 'B', 'W', 'H', 'O', 'L', 'E', '4', 0 };
int b_save(const b_whole *W, const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) return -1;
    uint32_t sh = B_SHAPES, rs = sizeof(b_rec);
    fwrite(MAGIC, 1, 8, f); fwrite(&sh, 4, 1, f); fwrite(&rs, 4, 1, f);
    fwrite(&W->nmet, 2, 1, f); fwrite(W->first, 1, 256, f); fwrite(W->n, 8, B_SHAPES, f);
    for (int o = 0; o < B_SHAPES; o++) fwrite(W->r[o], sizeof(b_rec), W->n[o], f);
    return fclose(f);
}
int b_open(b_whole *W, const char *path) {
    memset(W, 0, sizeof *W);
    int fd = open(path, O_RDONLY); if (fd < 0) return -1;
    struct stat st; if (fstat(fd, &st)) { close(fd); return -1; }
    char *c = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); close(fd);
    if (c == MAP_FAILED) return -1;
    if (memcmp(c, MAGIC, 8) || *(uint32_t *)(c + 8) != B_SHAPES || *(uint32_t *)(c + 12) != sizeof(b_rec)) { munmap(c, (size_t)st.st_size); return -2; }
    memcpy(&W->nmet, c + 16, 2); memcpy(W->first, c + 18, 256); memcpy(W->n, c + 274, 8 * B_SHAPES);
    char *p = c + 274 + 8 * B_SHAPES;
    for (int o = 0; o < B_SHAPES; o++) { W->r[o] = (b_rec *)p; p += W->n[o] * sizeof(b_rec); }
    W->map = c; W->maplen = (size_t)st.st_size; return 0;
}
static void meet_order(const b_whole *A, const b_whole *B, b_whole *out) {   /* provenance: A's order, then B's new symbols */
    uint8_t seen[256] = { 0 }; out->nmet = 0;
    for (int i = 0; i < A->nmet; i++) { seen[A->first[i]] = 1; out->first[out->nmet++] = A->first[i]; }
    for (int i = 0; i < B->nmet; i++) if (!seen[B->first[i]]) { seen[B->first[i]] = 1; out->first[out->nmet++] = B->first[i]; }
}
int b_merge(const b_whole *A, const b_whole *B, b_whole *out) {
    memset(out, 0, sizeof *out); meet_order(A, B, out);
    for (int o = 0; o < B_SHAPES; o++) {
        b_rec *r = malloc((A->n[o] + B->n[o] + 1) * sizeof *r); if (!r) return -1;
        uint64_t i = 0, j = 0, u = 0;
        while (i < A->n[o] || j < B->n[o]) {
            if (j == B->n[o] || (i < A->n[o] && A->r[o][i].k < B->r[o][j].k)) r[u++] = A->r[o][i++];
            else if (i == A->n[o] || B->r[o][j].k < A->r[o][i].k) r[u++] = B->r[o][j++];
            else { r[u] = A->r[o][i++]; for (int w = 0; w < 4; w++) r[u].m[w] |= B->r[o][j].m[w]; j++; u++; }
        }
        out->r[o] = r; out->n[o] = u;
    }
    return 0;
}
int b_diff(const b_whole *A, const b_whole *B, b_whole *out) {
    memset(out, 0, sizeof *out); meet_order(A, A, out);
    for (int o = 0; o < B_SHAPES; o++) {
        b_rec *r = malloc((A->n[o] + 1) * sizeof *r); if (!r) return -1;
        uint64_t i = 0, j = 0, u = 0;
        for (; i < A->n[o]; i++) {
            while (j < B->n[o] && B->r[o][j].k < A->r[o][i].k) j++;
            b_rec x = A->r[o][i]; int keep = 1;
            if (j < B->n[o] && B->r[o][j].k == x.k) { keep = 0; for (int w = 0; w < 4; w++) { x.m[w] &= ~B->r[o][j].m[w]; keep |= x.m[w] != 0; } }
            if (keep) r[u++] = x;
        }
        out->r[o] = r; out->n[o] = u;
    }
    return 0;
}
uint64_t b_hash(const b_whole *W) {
    uint64_t h = 1469598103934665603ULL;
    for (int o = 0; o < B_SHAPES; o++) {
        const unsigned char *c = (const unsigned char *)&W->n[o];
        for (int i = 0; i < 8; i++) { h ^= c[i]; h *= 1099511628211ULL; }
        c = (const unsigned char *)W->r[o];
        for (uint64_t i = 0; i < W->n[o] * sizeof(b_rec); i++) { h ^= c[i]; h *= 1099511628211ULL; }
    }
    return h;
}
uint64_t b_size(const b_whole *W) { uint64_t s = 274 + 8 * B_SHAPES; for (int o = 0; o < B_SHAPES; o++) s += W->n[o] * sizeof(b_rec); return s; }
void b_free(b_whole *W) {
    if (W->map) munmap(W->map, W->maplen); else for (int o = 0; o < B_SHAPES; o++) free(W->r[o]);
    memset(W, 0, sizeof *W);
}
static const b_rec *lookup(const b_rec *r, uint64_t n, uint64_t k) {
    uint64_t lo = 0, hi = n; b_acts++;
    while (lo < hi) { uint64_t mid = lo + (hi - lo) / 2; if (r[mid].k == k) { b_closures++; return &r[mid]; } if (r[mid].k < k) lo = mid + 1; else hi = mid; }
    return NULL;
}
void b_read(const b_whole *W, const uint8_t *s, uint64_t n, uint64_t t, uint8_t sig[256]) {
    memset(sig, 0, 256);
    for (int o = 0; o < B_SHAPES; o++) {
        int a, b; b_shape(o, &a, &b);
        const b_rec *r = lookup(W->r[o], W->n[o], b_key(s, n, t, a, b));
        if (r) for (int x = 0; x < 256; x++) if (r->m[x >> 6] >> (x & 63) & 1) sig[x]++;
    }
}
