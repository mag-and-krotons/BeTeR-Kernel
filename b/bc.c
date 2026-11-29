#define _POSIX_C_SOURCE 200809L
#include "bc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <math.h>

uint64_t bc_acts = 0;
#define TOTAL (1u << 20)

static uint64_t ctx(const uint8_t *s, uint64_t n, uint64_t t, int a, int circular) {
    uint64_t k = (uint64_t)a << 56;                              /* the order is part of the view */
    for (int d = 1; d <= a; d++) k |= (uint64_t)s[circular ? (t + n - (uint64_t)d) % n : t - (uint64_t)d] << (8 * (d - 1));
    return k;
}
typedef struct { uint64_t k, s; } pair;
static int paircmp(const void *x, const void *y) { const pair *p = x, *q = y; return p->k < q->k ? -1 : p->k > q->k ? 1 : (p->s < q->s ? -1 : p->s > q->s); }

static int from_counted(const pair *p, uint64_t m, bc_table *T) {      /* p sorted; equal pairs are counted */
    uint64_t u = 0, ns = 0;
    for (uint64_t i = 0; i < m; i++) { if (!i || p[i].k != p[i - 1].k) u++; if (!i || paircmp(&p[i], &p[i - 1])) ns++; }
    T->n = u; T->ns = ns; T->k = malloc((u ? u : 1) * 8); T->off = malloc((u + 1) * 4); T->s = malloc(ns ? ns : 1); T->c = malloc((ns ? ns : 1) * 4);
    if (!T->k || !T->off || !T->s || !T->c) return -1;
    uint64_t j = 0, q = 0;
    for (uint64_t i = 0; i < m; i++) {
        if (!i || p[i].k != p[i - 1].k) { T->k[j] = p[i].k; T->off[j] = (uint32_t)q; j++; }
        if (!i || paircmp(&p[i], &p[i - 1])) { T->s[q] = (uint8_t)p[i].s; T->c[q] = 0; q++; }
        T->c[q - 1]++;
    }
    T->off[u] = (uint32_t)ns; return 0;
}
int bc_build(const uint8_t *s, uint64_t n, bc_counts *C) {
    memset(C, 0, sizeof *C);
    pair *p = malloc((n ? n : 1) * sizeof *p); if (!p) return -1;
    for (int a = 0; a < BC_ORDERS; a++) {
        uint64_t m = 0;
        for (uint64_t t = (uint64_t)a; t < n; t++) { p[m].k = ctx(s, n, t, a, 0); p[m].s = s[t]; m++; }
        qsort(p, m, sizeof *p, paircmp);
        if (from_counted(p, m, &C->t[a])) return -1;
    }
    free(p); return 0;
}
static const char MAGIC[8] = { 'B', 'C', 'O', 'U', 'N', 'T', '1', 0 };
#define HDR (16 + 16 * BC_ORDERS)
int bc_save(const bc_counts *C, const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) return -1;
    uint32_t o = BC_ORDERS, z = 0; fwrite(MAGIC, 1, 8, f); fwrite(&o, 4, 1, f); fwrite(&z, 4, 1, f);
    for (int a = 0; a < BC_ORDERS; a++) { fwrite(&C->t[a].n, 8, 1, f); fwrite(&C->t[a].ns, 8, 1, f); }
    for (int a = 0; a < BC_ORDERS; a++) {
        const bc_table *T = &C->t[a]; static const uint8_t pad[8] = { 0 };
        fwrite(T->k, 8, T->n, f); fwrite(T->c, 4, T->ns, f); fwrite(T->off, 4, T->n + 1, f); fwrite(T->s, 1, T->ns, f);
        size_t x = (size_t)T->n * 8 + (T->n + 1) * 4 + (size_t)T->ns * 5; fwrite(pad, 1, (8 - x % 8) % 8, f);
    }
    return fclose(f);
}
int bc_open(bc_counts *C, const char *path) {
    memset(C, 0, sizeof *C);
    int fd = open(path, O_RDONLY); if (fd < 0) return -1;
    struct stat st; if (fstat(fd, &st)) { close(fd); return -1; }
    char *c = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); close(fd);
    if (c == MAP_FAILED) return -1;
    if (memcmp(c, MAGIC, 8)) { munmap(c, (size_t)st.st_size); return -2; }
    for (int a = 0; a < BC_ORDERS; a++) { memcpy(&C->t[a].n, c + 16 + 16 * a, 8); memcpy(&C->t[a].ns, c + 24 + 16 * a, 8); }
    char *p = c + HDR;
    for (int a = 0; a < BC_ORDERS; a++) {
        bc_table *T = &C->t[a];
        T->k = (uint64_t *)p; p += T->n * 8; T->c = (uint32_t *)p; p += T->ns * 4; T->off = (uint32_t *)p; p += (T->n + 1) * 4;
        T->s = (uint8_t *)p; p += T->ns; size_t x = (size_t)T->n * 8 + (T->n + 1) * 4 + (size_t)T->ns * 5; p += (8 - x % 8) % 8;
    }
    C->map = c; C->maplen = (size_t)st.st_size; return 0;
}
int bc_merge(const bc_counts *A, const bc_counts *B, bc_counts *out) {      /* how often: a sum */
    memset(out, 0, sizeof *out);
    for (int a = 0; a < BC_ORDERS; a++) {
        const bc_table *X = &A->t[a], *Y = &B->t[a];
        uint64_t total = 0; for (uint64_t i = 0; i < X->ns; i++) total += X->c[i]; for (uint64_t i = 0; i < Y->ns; i++) total += Y->c[i];
        (void)total;
        pair *p = malloc((X->ns + Y->ns + 1) * sizeof *p); uint32_t *w = malloc((X->ns + Y->ns + 1) * 4); if (!p || !w) return -1;
        uint64_t m = 0, i = 0, j = 0, ix = 0, iy = 0;
        while (i < X->ns || j < Y->ns) {
            while (ix + 1 <= X->n && X->off[ix + 1] <= i) ix++;
            while (iy + 1 <= Y->n && Y->off[iy + 1] <= j) iy++;
            pair x = { 0, 0 }, y = { 0, 0 }; if (i < X->ns) { x.k = X->k[ix]; x.s = X->s[i]; } if (j < Y->ns) { y.k = Y->k[iy]; y.s = Y->s[j]; }
            int c = i == X->ns ? 1 : j == Y->ns ? -1 : paircmp(&x, &y);
            if (c < 0) { p[m] = x; w[m++] = X->c[i++]; } else if (c > 0) { p[m] = y; w[m++] = Y->c[j++]; }
            else { p[m] = x; w[m++] = X->c[i++] + Y->c[j++]; }
        }
        bc_table *T = &out->t[a]; uint64_t u = 0; for (uint64_t q = 0; q < m; q++) if (!q || p[q].k != p[q - 1].k) u++;
        T->n = u; T->ns = m; T->k = malloc((u ? u : 1) * 8); T->off = malloc((u + 1) * 4); T->s = malloc(m ? m : 1); T->c = malloc((m ? m : 1) * 4);
        uint64_t jj = 0;
        for (uint64_t q = 0; q < m; q++) { if (!q || p[q].k != p[q - 1].k) { T->k[jj] = p[q].k; T->off[jj++] = (uint32_t)q; } T->s[q] = (uint8_t)p[q].s; T->c[q] = w[q]; }
        T->off[u] = (uint32_t)m; free(p); free(w);
    }
    return 0;
}
static uint64_t fnv(uint64_t h, const void *v, uint64_t len) { const unsigned char *c = v; for (uint64_t i = 0; i < len; i++) { h ^= c[i]; h *= 1099511628211ULL; } return h; }
uint64_t bc_hash(const bc_counts *C) {
    uint64_t h = 1469598103934665603ULL;
    for (int a = 0; a < BC_ORDERS; a++) { const bc_table *T = &C->t[a];
        h = fnv(h, &T->n, 8); h = fnv(h, &T->ns, 8); h = fnv(h, T->k, T->n * 8); h = fnv(h, T->off, (T->n + 1) * 4); h = fnv(h, T->s, T->ns); h = fnv(h, T->c, T->ns * 4); }
    return h;
}

/* ---- what a message adds, as it passes: per view, a short list of (symbol, count) ---- */
typedef struct { uint64_t k; int32_t head; } gview;                  /* head: first node, -1 = empty slot */
typedef struct { uint8_t s; uint32_t c; int32_t next; } gnode;
struct bc_grow { gview *v; uint64_t cap, n; gnode *nd; uint64_t nn, ncap; };
bc_grow *bc_grow_new(void) {
    bc_grow *g = calloc(1, sizeof *g); g->cap = 1 << 16; g->v = malloc(g->cap * sizeof *g->v);
    for (uint64_t i = 0; i < g->cap; i++) g->v[i].head = -1;
    g->ncap = 1 << 16; g->nd = malloc(g->ncap * sizeof *g->nd); return g;
}
void bc_grow_free(bc_grow *g) { if (g) { free(g->v); free(g->nd); free(g); } }
static uint64_t mix(uint64_t x) { x += 0x9E3779B97F4A7C15ULL; x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL; x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL; return x ^ (x >> 31); }
static gview *view(bc_grow *g, uint64_t k, int make) {
    if (make && g->n * 2 >= g->cap) {
        gview *old = g->v; uint64_t oc = g->cap; g->cap *= 2; g->v = malloc(g->cap * sizeof *g->v); g->n = 0;
        for (uint64_t i = 0; i < g->cap; i++) g->v[i].head = -1;
        for (uint64_t i = 0; i < oc; i++) if (old[i].head >= 0) { gview *d = view(g, old[i].k, 1); d->head = old[i].head; }
        free(old);
    }
    uint64_t i = mix(k) & (g->cap - 1);
    while (g->v[i].head >= 0 || (make && g->v[i].head == -2)) { if (g->v[i].k == k) return &g->v[i]; i = (i + 1) & (g->cap - 1); }
    if (!make) return NULL;
    g->v[i].k = k; g->v[i].head = -2; g->n++; return &g->v[i];          /* -2: a view with no symbol yet */
}
void bc_add(bc_grow *g, const uint8_t *s, uint64_t t) {
    for (int a = 0; a < BC_ORDERS && (uint64_t)a <= t; a++) {
        gview *v = view(g, ctx(s, 0, t, a, 0), 1); int32_t i = v->head;
        while (i >= 0 && g->nd[i].s != s[t]) i = g->nd[i].next;
        if (i < 0) {
            if (g->nn == g->ncap) { g->ncap *= 2; g->nd = realloc(g->nd, g->ncap * sizeof *g->nd); }
            i = (int32_t)g->nn++; g->nd[i].s = s[t]; g->nd[i].c = 0; g->nd[i].next = v->head < 0 ? -1 : v->head; v->head = i;
        }
        g->nd[i].c++;
    }
}
typedef struct { uint64_t k; uint32_t s, c; } gent;
static int gcmp(const void *x, const void *y) { const gent *p = x, *q = y; return p->k < q->k ? -1 : p->k > q->k ? 1 : (p->s < q->s ? -1 : p->s > q->s); }
uint64_t bc_grow_hash(const bc_counts *C, const bc_grow *g) {
    gent *v = malloc((g->nn ? g->nn : 1) * sizeof *v); uint64_t m = 0;
    for (uint64_t i = 0; i < g->cap; i++) for (int32_t j = g->v[i].head; j >= 0; j = g->nd[j].next) { v[m].k = g->v[i].k; v[m].s = g->nd[j].s; v[m].c = g->nd[j].c; m++; }
    qsort(v, m, sizeof *v, gcmp);
    uint64_t h = bc_hash(C);
    for (uint64_t i = 0; i < m; i++) { h = fnv(h, &v[i].k, 8); h = fnv(h, &v[i].s, 4); h = fnv(h, &v[i].c, 4); }
    free(v); return h;
}
static int u64cmp(const void *x, const void *y) { uint64_t a = *(const uint64_t *)x, b = *(const uint64_t *)y; return a < b ? -1 : a > b; }
uint64_t bc_state(const bc_counts *const *C, int nc) {
    uint64_t *id = malloc((nc ? nc : 1) * 8), h = 1469598103934665603ULL;
    for (int i = 0; i < nc; i++) id[i] = bc_hash(C[i]);
    qsort(id, (size_t)nc, 8, u64cmp);
    for (int i = 0; i < nc; i++) if (!i || id[i] != id[i - 1]) h = fnv(h, &id[i], 8);
    free(id); return h;
}
void bc_freq(const bc_counts *const *CC, int nc, const bc_grow *g, const uint8_t *s, uint64_t t, uint32_t F[256]) {
    uint64_t S = 256; for (int x = 0; x < 256; x++) F[x] = 1;
    uint32_t c[256]; uint8_t touched[256]; int nt;
    for (int a = 0; a < BC_ORDERS && (uint64_t)a <= t; a++) {         /* the empty view first, the longest last */
        uint64_t k = ctx(s, 0, t, a, 0), N = 0, u = 0; nt = 0;
        for (int src = 0; src < nc; src++) {
            const bc_table *T = &CC[src]->t[a]; uint64_t lo = 0, hi = T->n; bc_acts++;
            while (lo < hi) {
                uint64_t mid = lo + (hi - lo) / 2;
                if (T->k[mid] == k) {
                    for (uint32_t i = T->off[mid]; i < T->off[mid + 1]; i++) {
                        int x = T->s[i], seen = 0; for (int q = 0; q < nt; q++) if (touched[q] == x) { seen = 1; break; }
                        if (seen) c[x] += T->c[i]; else { c[x] = T->c[i]; touched[nt++] = (uint8_t)x; }
                    }
                    break;
                }
                if (T->k[mid] < k) lo = mid + 1; else hi = mid;
            }
        }
        if (g) { gview *v = view((bc_grow *)g, k, 0);
            if (v) for (int32_t j = v->head; j >= 0; j = g->nd[j].next) {
                int x = g->nd[j].s, seen = 0; for (int q = 0; q < nt; q++) if (touched[q] == x) { seen = 1; break; }
                if (seen) c[x] += g->nd[j].c; else { c[x] = g->nd[j].c; touched[nt++] = (uint8_t)x; } } }
        for (int q = 0; q < nt; q++) { N += c[touched[q]]; u++; }
        if (!N) continue;
        uint64_t T2 = (N + u) * S, nS = 0, cx[256] = { 0 };
        for (int q = 0; q < nt; q++) cx[touched[q]] = c[touched[q]];
        for (int x = 0; x < 256; x++) { uint64_t G = cx[x] * S + u * F[x]; F[x] = 1 + (uint32_t)(G * (uint64_t)(TOTAL - 256) / T2); nS += F[x]; }
        S = nS;
    }
}

/* ---- arithmetic coding in 32-bit integers ---- */
#define HALF 0x80000000ULL
#define Q1 0x40000000ULL
#define Q3 0xC0000000ULL
typedef struct { FILE *f; uint8_t byte; int nb; uint64_t bits; } bw;
static void putb(bw *b, int v) { b->byte = (uint8_t)(b->byte << 1 | (v & 1)); b->bits++; if (++b->nb == 8) { fputc(b->byte, b->f); b->byte = 0; b->nb = 0; } }
typedef struct { FILE *f; int byte, nb; } br;
static int getb(br *b) { if (!b->nb) { b->byte = fgetc(b->f); if (b->byte == EOF) return 0; b->nb = 8; } b->nb--; return (b->byte >> b->nb) & 1; }

/* ---- following a text already held: the last 12 symbols (one closure) find where they stood before ---- */
#define CLOSE 12
uint64_t bc_followed = 0;
static uint64_t h12(const uint8_t *s) { uint64_t h = 1469598103934665603ULL; for (int i = 0; i < CLOSE; i++) { h ^= s[i]; h *= 1099511628211ULL; } return h; }
typedef struct { uint64_t h, p; } hp;
static int hpcmp(const void *x, const void *y) { const hp *a = x, *b = y; return a->h < b->h ? -1 : a->h > b->h ? 1 : (a->p < b->p ? -1 : a->p > b->p); }
int bc_text_index(bc_text *T, const uint8_t *s, uint64_t n) {
    memset(T, 0, sizeof *T); T->s = s; T->n = n; if (n <= CLOSE) return 0;
    uint64_t m = n - CLOSE; hp *v = malloc(m * sizeof *v); if (!v) return -1;
    for (uint64_t p = CLOSE; p < n; p++) { v[p - CLOSE].h = h12(s + p - CLOSE); v[p - CLOSE].p = p; }   /* p: the symbol that followed */
    qsort(v, m, sizeof *v, hpcmp);
    T->h = malloc(m * 8); T->p = malloc(m * 8); uint64_t u = 0;
    for (uint64_t i = 0; i < m; i++) if (!i || v[i].h != v[i - 1].h) { T->h[u] = v[i].h; T->p[u] = v[i].p; u++; }      /* first place */
    T->m = u; free(v); return 0;
}
void bc_text_free(bc_text *T) { free(T->h); free(T->p); memset(T, 0, sizeof *T); }
typedef struct { uint64_t *h, *p; uint64_t cap, n; } seen;                 /* the message's own closures, as it passes */
static void seen_put(seen *S, uint64_t h, uint64_t p) {
    if (S->n * 2 >= S->cap) {
        uint64_t oc = S->cap, *oh = S->h, *op = S->p; S->cap = oc ? oc * 2 : 1 << 16; S->h = calloc(S->cap, 8); S->p = calloc(S->cap, 8); S->n = 0;
        for (uint64_t i = 0; i < oc; i++) if (op[i]) seen_put(S, oh[i], op[i]);
        free(oh); free(op);
    }
    uint64_t i = mix(h) & (S->cap - 1);
    while (S->p[i] && S->h[i] != h) i = (i + 1) & (S->cap - 1);
    if (!S->p[i]) { S->h[i] = h; S->n++; }
    S->p[i] = p;                                                            /* the most recent place */
}
static uint64_t seen_get(const seen *S, uint64_t h) {
    if (!S->cap) return 0;
    uint64_t i = mix(h) & (S->cap - 1);
    while (S->p[i]) { if (S->h[i] == h) return S->p[i]; i = (i + 1) & (S->cap - 1); }
    return 0;
}
typedef struct { const uint8_t *s; uint64_t p, len; int L, at; uint32_t hit[64], tried[64]; } follow;  /* following s at p for L symbols; how often it held,
                                                                       by length and by whether the counts' favourite agreed */
static int bucket(int L) { int b = (L - CLOSE) / 4; return b > 7 ? 7 : b; }
/* after symbol t of m has passed: keep following if it matched; otherwise look for a place to follow */
static void step_follow(follow *f, seen *S, const bc_text *X, int nx, const uint8_t *m, uint64_t t) {
    int ok = f->L && f->p < f->len && f->s[f->p] == m[t];
    if (f->L && f->p < f->len) { f->tried[f->at]++; f->hit[f->at] += ok; }
    if (ok) { f->p++; if (f->L < 1000) f->L++; }
    else f->L = 0;
    if (t + 1 < CLOSE) return;
    uint64_t h = h12(m + t + 1 - CLOSE);
    if (!f->L) {
        uint64_t q = seen_get(S, h);
        if (q && !memcmp(m + q - CLOSE, m + t + 1 - CLOSE, CLOSE)) { f->s = m; f->p = q; f->len = t + 1; f->L = CLOSE; }
        else for (int i = 0; i < nx && !f->L; i++) {
            const bc_text *T = &X[i]; uint64_t lo = 0, hi = T->m;
            while (lo < hi) { uint64_t mid = lo + (hi - lo) / 2; if (T->h[mid] < h) lo = mid + 1; else hi = mid; }
            if (lo < T->m && T->h[lo] == h && !memcmp(T->s + T->p[lo] - CLOSE, m + t + 1 - CLOSE, CLOSE)) { f->s = T->s; f->p = T->p[lo]; f->len = T->n; f->L = CLOSE; }
        }
    }
    if (f->s == m) f->len = t + 1;
    seen_put(S, h, t + 1);
}
/* raise the followed symbol to how often following has held, at this length, with the counts' favourite agreeing or
   not, and with the counts expecting it to a quarter, a half, three quarters or more: (hit + 1) / (tried + 2);
   never lower it below what the counts alone gave it */
static void lean(uint32_t F[256], follow *f) {
    if (!f->L || f->p >= f->len) return;
    int y = f->s[f->p], top = 0; uint64_t room = TOTAL - 256, S = 0;
    for (int x = 0; x < 256; x++) { S += F[x]; if (F[x] > F[top]) top = x; }
    uint64_t wy = (uint64_t)F[y] * room / S; int band = (int)(wy * 4 / room); if (band > 3) band = 3;   /* how much the counts expect it */
    f->at = (bucket(f->L) * 2 + (top == y)) * 4 + band;
    uint64_t W = room * (f->hit[f->at] + 1) / ((uint64_t)f->tried[f->at] + 2);
    if (W <= wy) return;                                         /* the counts already expect it as much */
    uint64_t R = room - W, So = S - F[y], sum = 0;
    for (int x = 0; x < 256; x++) if (x != y) { F[x] = 1 + (uint32_t)(So ? (uint64_t)F[x] * R / So : 0); sum += F[x]; }
    F[y] = (uint32_t)(TOTAL - sum > W ? W : TOTAL - sum);
}

int bc_send(const bc_counts *const *C, int nc, const bc_text *X, int nx, int grow, const uint8_t *msg, uint64_t n, const char *out, uint64_t *bits) {
    FILE *f = fopen(out, "wb"); if (!f) return -1;
    uint64_t h = bc_state(C, nc); fwrite("BM", 1, 2, f); fputc(grow, f); fwrite(&h, 8, 1, f); fwrite(&n, 8, 1, f);
    bw b = { f, 0, 0, 0 }; uint64_t low = 0, high = 0xFFFFFFFFULL, pend = 0; bc_grow *g = grow ? bc_grow_new() : NULL;
    follow fo = { 0 }; seen S = { 0 };
    int trace = getenv("B_TRACE") != NULL; double tr_bits[16] = { 0 }; uint64_t tr_n[16] = { 0 }, tr_right[16] = { 0 };
    for (uint64_t t = 0; t < n; t++) {
        uint32_t F[256], cl = 0, T = 0; bc_freq(C, nc, g, msg, t, F);
        uint32_t F0[256]; int on = fo.L && fo.p < fo.len, bk = on ? bucket(fo.L) : 0, agree = 0;
        if (trace && on) { memcpy(F0, F, sizeof F0); int top = 0; for (int x = 1; x < 256; x++) if (F[x] > F[top]) top = x; agree = top == fo.s[fo.p]; }
        lean(F, &fo); bc_followed += fo.L > 0;
        if (trace && on) {
            double S0 = 0, S1 = 0; for (int x = 0; x < 256; x++) { S0 += F0[x]; S1 += F[x]; }
            double d = log2(F0[msg[t]] / S0) - log2(F[msg[t]] / S1);       /* bits the lean cost here (negative: saved) */
            int i = bk * 2 + agree; (void)fo.at; tr_n[i]++; tr_bits[i] += d; tr_right[i] += fo.s[fo.p] == msg[t];
        }
        for (int x = 0; x < 256; x++) { if (x < msg[t]) cl += F[x]; T += F[x]; }
        uint64_t r = high - low + 1; high = low + r * (cl + F[msg[t]]) / T - 1; low = low + r * cl / T;
        for (;;) {
            if (high < HALF) { putb(&b, 0); while (pend) { putb(&b, 1); pend--; } }
            else if (low >= HALF) { putb(&b, 1); while (pend) { putb(&b, 0); pend--; } low -= HALF; high -= HALF; }
            else if (low >= Q1 && high < Q3) { pend++; low -= Q1; high -= Q1; }
            else break;
            low <<= 1; high = high << 1 | 1;
        }
        if (g) bc_add(g, msg, t);
        step_follow(&fo, &S, X, nx, msg, t);
    }
    pend++; { int v = low >= Q1; putb(&b, v); while (pend) { putb(&b, !v); pend--; } }
    while (b.nb) putb(&b, 0);
    if (trace) for (int i = 0; i < 16; i++) if (tr_n[i])
        fprintf(stderr, "length %2d-%-2d counts' favourite %-9s: %8llu symbols, following right %5.1f%%, lean cost %+9.0f bits\n",
                CLOSE + 4 * (i / 2), i / 2 == 7 ? 999 : CLOSE + 4 * (i / 2) + 3, i % 2 ? "agrees" : "disagrees", (unsigned long long)tr_n[i],
                100.0 * (double)tr_right[i] / (double)tr_n[i], tr_bits[i]);
    *bits = b.bits; bc_grow_free(g); free(S.h); free(S.p); return fclose(f);
}
int bc_receive(const bc_counts *const *C, int nc, const bc_text *X, int nx, int grow, const char *in, uint8_t **msg, uint64_t *n) {
    FILE *f = fopen(in, "rb"); if (!f) return -1;
    char mg[2]; uint64_t h; int gr;
    if (fread(mg, 1, 2, f) != 2 || mg[0] != 'B' || mg[1] != 'M') { fclose(f); return -2; }
    gr = fgetc(f); if (fread(&h, 8, 1, f) != 1 || fread(n, 8, 1, f) != 1) { fclose(f); return -2; }
    if (h != bc_state(C, nc)) { fclose(f); return -3; }
    if (gr != grow) { fclose(f); return -4; }
    br b = { f, 0, 0 }; uint64_t low = 0, high = 0xFFFFFFFFULL, v = 0; bc_grow *g = grow ? bc_grow_new() : NULL;
    follow fo = { 0 }; seen S = { 0 };
    for (int i = 0; i < 32; i++) v = v << 1 | (uint64_t)getb(&b);
    uint8_t *m = malloc(*n ? *n : 1);
    for (uint64_t t = 0; t < *n; t++) {
        uint32_t F[256], cum[257]; bc_freq(C, nc, g, m, t, F); lean(F, &fo);
        cum[0] = 0; for (int x = 0; x < 256; x++) cum[x + 1] = cum[x] + F[x];
        uint64_t r = high - low + 1, count = ((v - low + 1) * cum[256] - 1) / r; int x = 0; while (x < 255 && cum[x + 1] <= count) x++;
        high = low + r * cum[x + 1] / cum[256] - 1; low = low + r * cum[x] / cum[256];
        for (;;) {
            if (high < HALF) {} else if (low >= HALF) { low -= HALF; high -= HALF; v -= HALF; }
            else if (low >= Q1 && high < Q3) { low -= Q1; high -= Q1; v -= Q1; } else break;
            low <<= 1; high = high << 1 | 1; v = v << 1 | (uint64_t)getb(&b);
        }
        m[t] = (uint8_t)x; if (g) bc_add(g, m, t);
        step_follow(&fo, &S, X, nx, m, t);
    }
    *msg = m; bc_grow_free(g); free(S.h); free(S.p); fclose(f); return 0;
}
