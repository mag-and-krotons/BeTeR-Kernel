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
    fprintf(stderr, "beter build words.txt whole.bin | merge a.bin b.bin out.bin | ask whole.bin qu_lity |\n"
                    "      read whole.bin words.txt index.bin out.bin | band 13 - 6\n");
    return 2;
}
