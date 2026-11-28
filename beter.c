#define _POSIX_C_SOURCE 200809L
#include "beter.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---------------- band ---------------- */
beter_pos beter_band_pos(uint64_t n) { beter_pos p = { (int)(n % 3), (int)(n % 4) }; return p; }
beter_pos beter_band_add(beter_pos p, beter_pos q) {
    beter_pos r = { (p.place + q.place) % 3, (p.quarter + q.quarter) % 4 }; return r;
}
int beter_band_n(beter_pos p) { for (int n = 0; n < 12; n++) if (n % 3 == p.place && n % 4 == p.quarter) return n; return -1; }
beter_pos beter_band_take(beter_pos p, beter_pos q) { return beter_band_add(p, beter_band_pos(12 - beter_band_n(q))); }

/* ---------------- walk ---------------- */
int8_t  BETER_LADDER2[26];
int16_t BETER_TWIST[12][4];
static const char ORDER[] = "abzcydxewfvguhtisjrkqlpmon";

void beter_init(void) {
    for (int j = 0; j < 26; j++) {                      /* a 0; then half steps outward, the two ends alternating */
        int v2 = j == 0 ? 0 : (j % 2 ? (j + 1) / 2 : -j / 2);
        if (v2 > 9) v2 = 18 - v2;                        /* past 4.5 the walk turns back */
        if (v2 < -9) v2 = -18 - v2;
        BETER_LADDER2[ORDER[j] - 'a'] = (int8_t)v2;
    }
    int16_t c[4] = { 1, 0, 0, 0 };
    for (int d = 0; d < 12; d++) {                       /* one twist: multiply by zeta, zeta^4 = zeta^2 - 1 */
        memcpy(BETER_TWIST[d], c, sizeof c);
        int16_t n[4] = { (int16_t)-c[3], c[0], (int16_t)(c[1] + c[3]), c[2] };
        memcpy(c, n, sizeof c);
    }
}

/* ---------------- observers ---------------- */
void beter_obs_shape(int o, int *a, int *b) {
    *a = *b = 0;
    if (o >= 24) { *a = *b = -1; return; }
    int k = 0;
    for (int x = 0; x <= BETER_SPAN; x++) for (int y = 0; y <= BETER_SPAN; y++) {
        if (x == 0 && y == 0) continue;
        if (k++ == o) { *a = x; *b = y; return; }
    }
}

int beter_obs_key(int o, const int8_t *w, int L, int p, beter_key *k) {
    int a = 0, b = 0; beter_obs_shape(o, &a, &b);
    if (a < 0) { a = p; b = L - p - 1; }                 /* the whole word: to the silence on both sides */
    if (p < a || L - p - 1 < b) return 0;
    memset(k, 0, sizeof *k);
    for (int d = 1; d <= a; d++) { int8_t v = BETER_LADDER2[w[p - d]]; for (int i = 0; i < 4; i++) k->v[i] += v * BETER_TWIST[d % 12][i]; }
    for (int d = 1; d <= b; d++) { int8_t v = BETER_LADDER2[w[p + d]]; for (int i = 0; i < 4; i++) k->v[4 + i] -= v * BETER_TWIST[d % 12][i]; }
    if (o >= 24) { k->s = (uint8_t)p; k->e = (uint8_t)(L - p - 1); }   /* the word observer carries its steps */
    else { k->s = p == a; k->e = (L - p - 1) == b; }                     /* a span marks where it meets silence */
    return 1;
}

int beter_arr_key(int o, const int8_t *w, int p, beter_key *k) {
    int a = o < 5 ? o : p;                               /* o = 5: the whole prefix */
    if (p < a) return 0;
    memset(k, 0, sizeof *k);
    for (int d = 1; d <= a; d++) { int8_t v = BETER_LADDER2[w[p - d]]; for (int i = 0; i < 4; i++) k->v[i] += v * BETER_TWIST[d % 12][i]; }
    k->s = o < 5 ? (uint8_t)(p == a) : (uint8_t)p;       /* where the arriving walk met the silence before the word */
    k->e = 255;
    return 1;
}

/* ---------------- whole ---------------- */
static int keycmp(const beter_key *x, const beter_key *y) { return memcmp(x, y, sizeof(beter_key)); }
static int reccmp(const void *x, const void *y) { return keycmp(&((const beter_rec *)x)->k, &((const beter_rec *)y)->k); }

int beter_whole_build(const int8_t *letters, const int *lens, size_t nwords, beter_whole *W) {
    memset(W, 0, sizeof *W);
    size_t nl = 0; for (size_t i = 0; i < nwords; i++) nl += (size_t)lens[i];
    for (int o = 0; o < BETER_NTAB; o++) {
        beter_rec *r = malloc((nl + nwords) * sizeof *r); if (!r) return -1;
        size_t m = 0, off = 0;
        for (size_t i = 0; i < nwords; i++) {
            const int8_t *w = letters + off; int L = lens[i];
            if (o < BETER_NOBS) {
                for (int p = 0; p < L; p++) if (beter_obs_key(o, w, L, p, &r[m].k)) { r[m].mask = 1u << w[p]; m++; }
            } else if (L > 0) {                          /* what follows each prefix: a letter, or the end */
                for (int p = 0; p <= L; p++) if (beter_arr_key(o - BETER_NOBS, w, p, &r[m].k)) { r[m].mask = (uint32_t)(p < L ? w[p] : BETER_END); m++; }
            }
            off += (size_t)L;
        }
        qsort(r, m, sizeof *r, reccmp);
        if (o < BETER_NOBS) {
            size_t u = 0;                                /* one record per walk: the union of the letters met */
            for (size_t i = 0; i < m; i++) {
                if (u && keycmp(&r[u - 1].k, &r[i].k) == 0) r[u - 1].mask |= r[i].mask;
                else r[u++] = r[i];
            }
            W->r[o] = realloc(r, (u ? u : 1) * sizeof *r); W->n[o] = u;
        } else {
            size_t u = 0; for (size_t i = 0; i < m; i++) if (!i || keycmp(&r[i - 1].k, &r[i].k)) u++;
            beter_crec *cr = calloc(u ? u : 1, sizeof *cr); if (!cr) return -1;
            size_t j = (size_t)-1;                       /* one record per walk: how often each symbol followed */
            for (size_t i = 0; i < m; i++) {
                if (!i || keycmp(&r[i - 1].k, &r[i].k)) { j++; cr[j].k = r[i].k; }
                cr[j].c[r[i].mask]++;
            }
            free(r); W->cr[o - BETER_NOBS] = cr; W->n[o] = u;
        }
    }
    return 0;
}

static const char MAGIC[8] = { 'B', 'E', 'T', 'E', 'R', 'W', 'H', '3' };

int beter_whole_save(const beter_whole *W, const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) return -1;
    uint32_t nobs = BETER_NTAB, recsz = sizeof(beter_rec);
    fwrite(MAGIC, 1, 8, f); fwrite(&nobs, 4, 1, f); fwrite(&recsz, 4, 1, f);
    fwrite(W->n, sizeof(uint64_t), BETER_NTAB, f);
    for (int o = 0; o < BETER_NOBS; o++) fwrite(W->r[o], sizeof(beter_rec), W->n[o], f);
    for (int o = 0; o < BETER_NARR; o++) fwrite(W->cr[o], sizeof(beter_crec), W->n[BETER_NOBS + o], f);
    return fclose(f);
}

int beter_whole_open(beter_whole *W, const char *path) {
    memset(W, 0, sizeof *W);
    int fd = open(path, O_RDONLY); if (fd < 0) return -1;
    struct stat st; if (fstat(fd, &st)) { close(fd); return -1; }
    void *m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); close(fd);
    if (m == MAP_FAILED) return -1;
    const char *c = m;
    if (memcmp(c, MAGIC, 8) || *(const uint32_t *)(c + 8) != BETER_NTAB || *(const uint32_t *)(c + 12) != sizeof(beter_rec)) {
        munmap(m, (size_t)st.st_size); return -2;
    }
    memcpy(W->n, c + 16, sizeof W->n);
    const char *p = c + 16 + sizeof W->n;
    for (int o = 0; o < BETER_NOBS; o++) { W->r[o] = (beter_rec *)p; p += W->n[o] * sizeof(beter_rec); }
    for (int o = 0; o < BETER_NARR; o++) { W->cr[o] = (beter_crec *)p; p += W->n[BETER_NOBS + o] * sizeof(beter_crec); }
    W->map = m; W->maplen = (size_t)st.st_size;
    return 0;
}

int beter_whole_merge(const beter_whole *A, const beter_whole *B, beter_whole *out) {
    memset(out, 0, sizeof *out);
    for (int o = 0; o < BETER_NOBS; o++) {              /* letters met: a union */
        beter_rec *r = malloc((A->n[o] + B->n[o] + 1) * sizeof *r); if (!r) return -1;
        size_t i = 0, j = 0, u = 0;
        while (i < A->n[o] || j < B->n[o]) {
            int c = i == A->n[o] ? 1 : j == B->n[o] ? -1 : keycmp(&A->r[o][i].k, &B->r[o][j].k);
            if (c < 0) r[u++] = A->r[o][i++];
            else if (c > 0) r[u++] = B->r[o][j++];
            else { r[u] = A->r[o][i++]; r[u++].mask |= B->r[o][j++].mask; }
        }
        out->r[o] = r; out->n[o] = u;
    }
    for (int o = 0; o < BETER_NARR; o++) {              /* how often: an addition */
        uint64_t na = A->n[BETER_NOBS + o], nb = B->n[BETER_NOBS + o];
        const beter_crec *a = A->cr[o], *b = B->cr[o];
        beter_crec *r = malloc((na + nb + 1) * sizeof *r); if (!r) return -1;
        size_t i = 0, j = 0, u = 0;
        while (i < na || j < nb) {
            int c = i == na ? 1 : j == nb ? -1 : keycmp(&a[i].k, &b[j].k);
            if (c < 0) r[u++] = a[i++];
            else if (c > 0) r[u++] = b[j++];
            else { r[u] = a[i++]; for (int s = 0; s < 27; s++) r[u].c[s] += b[j].c[s]; j++; u++; }
        }
        out->cr[o] = r; out->n[BETER_NOBS + o] = u;
    }
    return 0;
}

void beter_whole_free(beter_whole *W) {
    if (W->map) munmap(W->map, W->maplen);
    else { for (int o = 0; o < BETER_NOBS; o++) free(W->r[o]); for (int o = 0; o < BETER_NARR; o++) free(W->cr[o]); }
    memset(W, 0, sizeof *W);
}

/* ---------------- read ---------------- */
uint64_t beter_acts = 0, beter_closures = 0;
static uint32_t lookup(const beter_rec *r, uint64_t n, const beter_key *k) {
    uint64_t lo = 0, hi = n; beter_acts++;
    while (lo < hi) {
        uint64_t mid = lo + (hi - lo) / 2; int c = keycmp(&r[mid].k, k);
        if (c == 0) { beter_closures++; return r[mid].mask; }
        if (c < 0) lo = mid + 1; else hi = mid;
    }
    return 0;
}

void beter_read(const beter_whole *W, const int8_t *w, int L, int p, uint8_t sig[26]) {
    memset(sig, 0, 26);
    beter_key k;
    for (int o = 0; o < BETER_NOBS; o++) {
        if (!beter_obs_key(o, w, L, p, &k)) continue;
        uint32_t m = lookup(W->r[o], W->n[o], &k);
        for (int c = 0; c < 26; c++) if (m >> c & 1u) sig[c]++;
    }
}

static const beter_crec *clookup(const beter_crec *r, uint64_t n, const beter_key *k) {
    uint64_t lo = 0, hi = n; beter_acts++;
    while (lo < hi) {
        uint64_t mid = lo + (hi - lo) / 2; int c = keycmp(&r[mid].k, k);
        if (c == 0) { beter_closures++; return &r[mid]; }
        if (c < 0) lo = mid + 1; else hi = mid;
    }
    return NULL;
}

void beter_next_freq(const beter_whole *W, const int8_t *w, int p, uint32_t F[27]) {
    uint64_t S = 27;
    for (int s = 0; s < 27; s++) F[s] = 1;              /* before any walk: every symbol open */
    beter_key k;
    for (int o = 0; o < BETER_NARR; o++) {             /* shortest walk first, the whole prefix last */
        if (!beter_arr_key(o, w, p, &k)) continue;
        const beter_crec *r = clookup(W->cr[o], W->n[BETER_NOBS + o], &k);
        if (!r) continue;
        uint64_t N = 0, u = 0, G[27], T;
        for (int s = 0; s < 27; s++) { N += r->c[s]; u += r->c[s] > 0; }
        for (int s = 0; s < 27; s++) G[s] = (uint64_t)r->c[s] * S + u * F[s];
        T = (N + u) * S; S = 0;
        for (int s = 0; s < 27; s++) { F[s] = 1 + (uint32_t)((G[s] * (65536 - 27)) / T); S += F[s]; }
    }
}

uint64_t beter_whole_hash(const beter_whole *W) {        /* FNV-1a over the whole as it stands: a name, not a seal */
    uint64_t h = 1469598103934665603ULL;
    for (int o = 0; o < BETER_NTAB; o++) {
        const unsigned char *b = (const unsigned char *)&W->n[o];
        for (size_t i = 0; i < sizeof(uint64_t); i++) { h ^= b[i]; h *= 1099511628211ULL; }
        size_t len = o < BETER_NOBS ? W->n[o] * sizeof(beter_rec) : W->n[o] * sizeof(beter_crec);
        b = o < BETER_NOBS ? (const unsigned char *)W->r[o] : (const unsigned char *)W->cr[o - BETER_NOBS];
        for (size_t i = 0; i < len; i++) { h ^= b[i]; h *= 1099511628211ULL; }
    }
    return h;
}
