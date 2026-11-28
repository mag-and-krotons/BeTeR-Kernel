/* beter: build | merge | ask | read | band */
#define _POSIX_C_SOURCE 200809L
#include "beter.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int load_words(const char *path, int8_t **letters, int **lens, size_t *nw) {
    FILE *f = fopen(path, "r"); if (!f) return -1;
    size_t cap = 1 << 20, lcap = 1 << 24, n = 0, nl = 0;
    int *L = malloc(cap * sizeof *L); int8_t *s = malloc(lcap);
    char *line = NULL; size_t sz = 0; ssize_t got;
    while ((got = getline(&line, &sz, f)) >= 0) {
        int len = 0;
        for (ssize_t i = 0; i < got; i++) {
            char c = line[i];
            if (c < 'a' || c > 'z') continue;
            if (nl == lcap) { lcap *= 2; s = realloc(s, lcap); }
            s[nl++] = (int8_t)(c - 'a'); len++;
        }
        if (n == cap) { cap *= 2; L = realloc(L, cap * sizeof *L); }
        L[n++] = len;                                   /* an empty line is an unknown word: a silence */
    }
    free(line); fclose(f); *letters = s; *lens = L; *nw = n; return 0;
}


/* ---- bits on the wire ---- */
typedef struct { FILE *f; uint8_t byte; int n; uint64_t bits; } bitw;
static void putbit(bitw *b, int v) { b->byte = (uint8_t)(b->byte << 1 | (v & 1)); b->bits++; if (++b->n == 8) { fputc(b->byte, b->f); b->byte = 0; b->n = 0; } }
static void flushbits(bitw *b) { while (b->n) putbit(b, 0); }
static void put_gamma(bitw *b, uint32_t N) {              /* N >= 1: k zeros, then N in k + 1 bits */
    int k = 0; while ((N >> (k + 1)) != 0) k++;
    for (int i = 0; i < k; i++) putbit(b, 0);
    for (int i = k; i >= 0; i--) putbit(b, (int)(N >> i) & 1);
}
typedef struct { FILE *f; int byte, n; } bitr;
static int getbit(bitr *b) { if (b->n == 0) { b->byte = fgetc(b->f); if (b->byte == EOF) return -1; b->n = 8; } b->n--; return (b->byte >> b->n) & 1; }
static int64_t get_gamma(bitr *b) {
    int k = 0, v; while ((v = getbit(b)) == 0) k++;
    if (v < 0) return -1;
    uint32_t N = 1; for (int i = 0; i < k; i++) { int x = getbit(b); if (x < 0) return -1; N = N << 1 | (uint32_t)x; }
    return N;
}
/* the order in which the reader meets the 27 symbols: strongest signal first, then a..z, end */
static int rank_of(const uint8_t sig[27], int sym) {
    int r = 0; for (int c = 0; c < 27; c++) if (sig[c] > sig[sym] || (sig[c] == sig[sym] && c < sym)) r++;
    return r;
}
static int sym_at(const uint8_t sig[27], int rank) {
    for (int c = 0; c < 27; c++) if (rank_of(sig, c) == rank) return c;
    return -1;
}

static void peak(const uint8_t sig[26], char *out) {
    int mx = 0, k = 0; for (int c = 0; c < 26; c++) if (sig[c] > mx) mx = sig[c];
    if (mx) for (int c = 0; c < 26; c++) if (sig[c] == mx) out[k++] = (char)('a' + c);
    out[k] = 0;
}

int main(int argc, char **argv) {
    beter_init();
    if (argc >= 4 && !strcmp(argv[1], "build")) {             /* beter build words.txt whole.bin */
        int8_t *s; int *L; size_t n; beter_whole W;
        if (load_words(argv[2], &s, &L, &n)) { perror(argv[2]); return 1; }
        if (beter_whole_build(s, L, n, &W)) { fprintf(stderr, "out of memory\n"); return 1; }
        if (beter_whole_save(&W, argv[3])) { perror(argv[3]); return 1; }
        uint64_t t = 0; for (int o = 0; o < BETER_NOBS; o++) t += W.n[o];
        printf("%zu words; %llu walks held across %d observers -> %s\n", n, (unsigned long long)t, BETER_NOBS, argv[3]);
        return 0;
    }
    if (argc >= 5 && !strcmp(argv[1], "merge")) {             /* beter merge a.bin b.bin out.bin */
        beter_whole A, B, M;
        if (beter_whole_open(&A, argv[2]) || beter_whole_open(&B, argv[3])) { fprintf(stderr, "cannot open\n"); return 1; }
        beter_whole_merge(&A, &B, &M); beter_whole_save(&M, argv[4]);
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "ask")) {               /* beter ask whole.bin qu_lity */
        beter_whole W; if (beter_whole_open(&W, argv[2])) { fprintf(stderr, "cannot open %s\n", argv[2]); return 1; }
        const char *q = argv[3]; int L = (int)strlen(q), p = -1; int8_t w[BETER_MAXLEN];
        if (L > BETER_MAXLEN) { fprintf(stderr, "word too long\n"); return 1; }
        for (int i = 0; i < L; i++) { if (q[i] == '_') { p = i; w[i] = 0; } else w[i] = (int8_t)(q[i] - 'a'); }
        if (p < 0) { fprintf(stderr, "mark the missing letter with _\n"); return 1; }
        uint8_t sig[26]; char out[27]; beter_read(&W, w, L, p, sig); peak(sig, out);
        printf("%s -> %s   (signal:", q, out[0] ? out : "nothing returns");
        for (int c = 0; c < 26; c++) if (sig[c]) printf(" %c%d", 'a' + c, sig[c]);
        printf(")\n"); return 0;
    }
    if (argc >= 6 && !strcmp(argv[1], "read")) {              /* beter read whole.bin words.txt index.bin out.bin */
        beter_whole W; int8_t *s; int *L; size_t n;
        if (beter_whole_open(&W, argv[2]) || load_words(argv[3], &s, &L, &n)) { fprintf(stderr, "cannot open\n"); return 1; }
        size_t nl = 0; for (size_t i = 0; i < n; i++) nl += (size_t)L[i];
        int64_t *wstart = malloc(nl * sizeof *wstart); int *wlen = malloc(nl * sizeof *wlen), *wpos = malloc(nl * sizeof *wpos);
        size_t off = 0; for (size_t i = 0; i < n; i++) { for (int p = 0; p < L[i]; p++) { wstart[off + p] = (int64_t)off; wlen[off + p] = L[i]; wpos[off + p] = p; } off += (size_t)L[i]; }
        FILE *fi = fopen(argv[4], "rb"), *fo = fopen(argv[5], "wb"); int64_t t; uint8_t sig[26]; size_t k = 0;
        while (fread(&t, 8, 1, fi) == 1) { beter_read(&W, s + wstart[t], wlen[t], wpos[t], sig); fwrite(sig, 1, 26, fo); k++; }
        fclose(fi); fclose(fo); printf("%zu letters read\n", k); return 0;
    }
    if (argc >= 5 && !strcmp(argv[1], "band")) {              /* beter band 13 - 6 */
        beter_pos p = beter_band_pos((uint64_t)atoll(argv[2])), q = beter_band_pos((uint64_t)atoll(argv[4]));
        beter_pos r = argv[3][0] == '-' ? beter_band_take(p, q) : beter_band_add(p, q);
        printf("(%d, %d) = %d\n", r.place, r.quarter, beter_band_n(r)); return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "hash")) {              /* beter hash whole.bin */
        beter_whole W; if (beter_whole_open(&W, argv[2])) { fprintf(stderr, "cannot open %s\n", argv[2]); return 1; }
        printf("%016llx\n", (unsigned long long)beter_whole_hash(&W)); return 0;
    }
    if (argc >= 5 && !strcmp(argv[1], "send")) {              /* beter send whole.bin message.txt out.b */
        beter_whole W; int8_t *s; int *L; size_t n;
        if (beter_whole_open(&W, argv[2]) || load_words(argv[3], &s, &L, &n)) { fprintf(stderr, "cannot open\n"); return 1; }
        FILE *fo = fopen(argv[4], "wb"); uint64_t h = beter_whole_hash(&W), nw = 0, nl = 0;
        for (size_t i = 0; i < n; i++) if (L[i]) nw++;
        fwrite("B1", 1, 2, fo); fwrite(&h, 8, 1, fo); fwrite(&nw, 8, 1, fo);
        bitw b = { fo, 0, 0, 0 }; size_t off = 0; uint64_t closed = 0, syms = 0;
        for (size_t i = 0; i < n; i++) {
            if (L[i]) for (int p = 0; p <= L[i]; p++) {
                uint8_t sig[27]; beter_read_next(&W, s + off, p, sig);
                int sym = p < L[i] ? s[off + p] : BETER_END, r = rank_of(sig, sym);
                put_gamma(&b, (uint32_t)r + 1); closed += r == 0; syms++;
            }
            off += (size_t)L[i]; nl += (uint64_t)L[i];
        }
        flushbits(&b); fclose(fo);
        printf("%llu words, %llu letters: %llu bits sent (%.3f per letter, ends included); first in the signal: %.2f%% of symbols\n",
               (unsigned long long)nw, (unsigned long long)nl, (unsigned long long)b.bits, (double)b.bits / (double)nl, 100.0 * (double)closed / (double)syms);
        return 0;
    }
    if (argc >= 5 && !strcmp(argv[1], "receive")) {           /* beter receive whole.bin in.b out.txt */
        beter_whole W; if (beter_whole_open(&W, argv[2])) { fprintf(stderr, "cannot open %s\n", argv[2]); return 1; }
        FILE *fi = fopen(argv[3], "rb"), *fo = fopen(argv[4], "w"); char mg[2]; uint64_t h, nw;
        if (fread(mg, 1, 2, fi) != 2 || mg[0] != 'B' || mg[1] != '1' || fread(&h, 8, 1, fi) != 1 || fread(&nw, 8, 1, fi) != 1) { fprintf(stderr, "not a B message\n"); return 1; }
        if (h != beter_whole_hash(&W)) {
            fprintf(stderr, "refused: the message was read against whole %016llx, this whole is %016llx\n",
                    (unsigned long long)h, (unsigned long long)beter_whole_hash(&W)); return 3;
        }
        bitr b = { fi, 0, 0 };
        for (uint64_t i = 0; i < nw; i++) {
            int8_t w[64]; int p = 0;
            for (;;) {
                uint8_t sig[27]; beter_read_next(&W, w, p, sig);
                int64_t g = get_gamma(&b); if (g < 1) { fprintf(stderr, "truncated\n"); return 1; }
                int sym = sym_at(sig, (int)(g - 1));
                if (sym == BETER_END || p == 63) break;
                w[p++] = (int8_t)sym;
            }
            for (int j = 0; j < p; j++) fputc('a' + w[j], fo);
            fputc('\n', fo);
        }
        fclose(fo); printf("%llu words received\n", (unsigned long long)nw); return 0;
    }
    if (argc >= 5 && !strcmp(argv[1], "audit")) {             /* beter audit whole.bin words.txt qu_lity */
        beter_whole W; int8_t *s; int *L; size_t n;
        if (beter_whole_open(&W, argv[2]) || load_words(argv[3], &s, &L, &n)) { fprintf(stderr, "cannot open\n"); return 1; }
        const char *q = argv[4]; int QL = (int)strlen(q), qp = -1; int8_t qw[BETER_MAXLEN];
        for (int i = 0; i < QL; i++) { if (q[i] == '_') { qp = i; qw[i] = 0; } else qw[i] = (int8_t)(q[i] - 'a'); }
        uint8_t sig[26]; char pk[27]; beter_read(&W, qw, QL, qp, sig); peak(sig, pk);
        printf("%s -> %s\n", q, pk[0] ? pk : "nothing returns");
        beter_key qk[BETER_NOBS]; int need[BETER_NOBS], left = 0;
        for (int o = 0; o < BETER_NOBS; o++) { need[o] = beter_obs_key(o, qw, QL, qp, &qk[o]); left += need[o]; }
        size_t off = 0;
        for (size_t i = 0; i < n && left; i++) {
            for (int p = 0; p < L[i] && left; p++) for (int o = 0; o < BETER_NOBS; o++) {
                beter_key k; if (!need[o] || !beter_obs_key(o, s + off, L[i], p, &k) || memcmp(&k, &qk[o], sizeof k)) continue;
                if (!strchr(pk, 'a' + s[off + p])) continue;
                int a, bb; beter_obs_shape(o, &a, &bb);
                char lab[32];
                if (a < 0) snprintf(lab, sizeof lab, "whole word"); else snprintf(lab, sizeof lab, "%d before, %d after", a, bb);
                printf("  observer %-18s returns at word %zu: ", lab, i);
                for (int j = 0; j < L[i]; j++) putchar(j == p ? 'A' + s[off + j] : 'a' + s[off + j]);
                putchar('\n'); need[o] = 0; left--;
            }
            off += (size_t)L[i];
        }
        return 0;
    }
    fprintf(stderr, "beter build words.txt whole.bin | merge a.bin b.bin out.bin | ask whole.bin qu_lity |\n"
                    "      read whole.bin words.txt index.bin out.bin | band 13 - 6 | hash whole.bin |\n"
                    "      send whole.bin message.txt out.b | receive whole.bin in.b out.txt | audit whole.bin words.txt qu_lity\n");
    return 2;
}
