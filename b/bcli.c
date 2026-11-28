/* b: build | read | merge | diff | apply | hash | ask | beat */
#define _POSIX_C_SOURCE 200809L
#include "b.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static uint8_t *slurp(const char *path, uint64_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *s = malloc((size_t)L + 1); *n = fread(s, 1, (size_t)L, f); fclose(f); return s;
}
static int openw(b_whole *W, const char *p) { if (b_open(W, p)) { fprintf(stderr, "cannot open whole %s\n", p); return 1; } return 0; }
int main(int argc, char **argv) {
    if (argc >= 3 && !strcmp(argv[1], "beat")) {
        struct timespec t0, t1; b_acts = b_closures = 0; clock_gettime(CLOCK_MONOTONIC, &t0);
        int rc = main(argc - 1, argv + 1); clock_gettime(CLOCK_MONOTONIC, &t1);
        double sec = (double)(t1.tv_sec - t0.tv_sec) + 1e-9 * (double)(t1.tv_nsec - t0.tv_nsec);
        fprintf(stderr, "beat: %llu acts, %llu closures, %.3f s here: %.2f million acts per second\n", (unsigned long long)b_acts,
                (unsigned long long)b_closures, sec, sec > 0 ? (double)b_acts / sec / 1e6 : 0.0);
        return rc;
    }
    if (argc >= 4 && !strcmp(argv[1], "build")) {             /* b build stream out.bin */
        uint64_t n; uint8_t *s = slurp(argv[2], &n); b_whole W; if (!s || b_build(s, n, &W)) { fprintf(stderr, "cannot build\n"); return 1; }
        b_save(&W, argv[3]); uint64_t t = 0; for (int o = 0; o < B_SHAPES; o++) t += W.n[o];
        printf("%llu symbols (%u distinct, first met: ", (unsigned long long)n, W.nmet);
        for (int i = 0; i < W.nmet && i < 24; i++) putchar(W.first[i] >= 32 && W.first[i] < 127 ? W.first[i] : '?');
        printf("...); %llu views held -> %s (%llu bytes)\n", (unsigned long long)t, argv[3], (unsigned long long)b_size(&W)); return 0;
    }
    if (argc >= 6 && !strcmp(argv[1], "read")) {              /* b read whole.bin stream index.bin out.bin */
        b_whole W; uint64_t n, t; uint8_t sig[256]; if (openw(&W, argv[2])) return 1;
        uint8_t *s = slurp(argv[3], &n); FILE *fi = fopen(argv[4], "rb"), *fo = fopen(argv[5], "wb"); uint64_t k = 0;
        while (fread(&t, 8, 1, fi) == 1) { b_read(&W, s, n, t, sig); fwrite(sig, 1, 256, fo); k++; }
        fclose(fi); fclose(fo); printf("%llu symbols read\n", (unsigned long long)k); return 0;
    }
    if (argc >= 5 && (!strcmp(argv[1], "merge") || !strcmp(argv[1], "diff") || !strcmp(argv[1], "apply"))) {
        b_whole A, B, M; if (openw(&A, argv[2]) || openw(&B, argv[3])) return 1;
        if (!strcmp(argv[1], "diff")) b_diff(&A, &B, &M); else b_merge(&A, &B, &M);
        b_save(&M, argv[4]); printf("%s -> %s (%llu bytes)\n", argv[1], argv[4], (unsigned long long)b_size(&M)); return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "hash")) { b_whole W; if (openw(&W, argv[2])) return 1; printf("%016llx\n", (unsigned long long)b_hash(&W)); return 0; }
    if (argc >= 5 && !strcmp(argv[1], "ask")) {               /* b ask whole.bin "text" position */
        b_whole W; if (openw(&W, argv[2])) return 1;
        const uint8_t *s = (const uint8_t *)argv[3]; uint64_t n = strlen(argv[3]), t = (uint64_t)atoll(argv[4]); uint8_t sig[256];
        b_read(&W, s, n, t, sig); int mx = 0; for (int x = 0; x < 256; x++) if (sig[x] > mx) mx = sig[x];
        printf("at %llu of \"%s\": ", (unsigned long long)t, argv[3]);
        if (!mx) printf("nothing returns"); else for (int x = 0; x < 256; x++) if (sig[x] == mx) printf("'%c' ", x >= 32 && x < 127 ? x : '?');
        printf("(peak %d of %d observers)\n", mx, B_SHAPES); return 0;
    }
    fprintf(stderr, "b build stream out.bin | read whole.bin stream index.bin out.bin | merge A B out | diff A B out |\n"
                    "  apply A delta out | hash whole.bin | ask whole.bin \"text\" pos | beat <command>\n");
    return 2;
}
