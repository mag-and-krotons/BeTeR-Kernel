/* b: build | read | merge | diff | apply | hash | ask | beat */
#define _POSIX_C_SOURCE 200809L
#include "b.h"
#include "bc.h"
#include "bmed.h"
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
int b_node_main(int argc, char **argv);
int main(int argc, char **argv) {
    if (argc >= 2 && (!strcmp(argv[1], "node") || !strcmp(argv[1], "store") || !strcmp(argv[1], "release") || !strcmp(argv[1], "releases")
                      || !strcmp(argv[1], "checkout") || !strcmp(argv[1], "rebuild") || !strcmp(argv[1], "meet") || !strcmp(argv[1], "mail")
                      || !strcmp(argv[1], "inbox") || !strcmp(argv[1], "id"))) return b_node_main(argc, argv);
    if (argc >= 3 && !strcmp(argv[1], "beat")) {
        struct timespec t0, t1; b_acts = b_closures = bc_acts = 0; clock_gettime(CLOCK_MONOTONIC, &t0);
        int rc = main(argc - 1, argv + 1); clock_gettime(CLOCK_MONOTONIC, &t1);
        double sec = (double)(t1.tv_sec - t0.tv_sec) + 1e-9 * (double)(t1.tv_nsec - t0.tv_nsec);
        fprintf(stderr, "beat: %llu acts, %llu closures, %.3f s here: %.2f million acts per second\n", (unsigned long long)(b_acts + bc_acts),
                (unsigned long long)b_closures, sec, sec > 0 ? (double)(b_acts + bc_acts) / sec / 1e6 : 0.0);
        return rc;
    }
    if (argc >= 4 && !strcmp(argv[1], "build")) {             /* b build stream out.bin */
        uint64_t n; uint8_t *s = slurp(argv[2], &n); b_whole W; if (!s || b_build(s, n, &W)) { fprintf(stderr, "cannot build\n"); return 1; }
        b_save(&W, argv[3]); uint64_t t = b_views(&W);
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
    if (argc >= 4 && !strcmp(argv[1], "count")) {             /* b count stream out.cnt */
        uint64_t n; uint8_t *s = slurp(argv[2], &n); bc_counts C; if (!s || bc_build(s, n, &C)) { fprintf(stderr, "cannot count\n"); return 1; }
        bc_save(&C, argv[3]); uint64_t v = 0; for (int a = 0; a < BC_ORDERS; a++) v += C.t[a].n;
        printf("%llu symbols; %llu arriving views counted -> %s\n", (unsigned long long)n, (unsigned long long)v, argv[3]); return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "chash")) { bc_counts C; if (bc_open(&C, argv[2])) { fprintf(stderr, "cannot open %s\n", argv[2]); return 1; }
        printf("%016llx\n", (unsigned long long)bc_hash(&C)); return 0; }
    if (argc >= 5 && !strcmp(argv[1], "send")) {              /* b send counts.cnt message out.bm [still] */
        bc_counts C; uint64_t n, bits, after; if (bc_open(&C, argv[2])) { fprintf(stderr, "cannot open %s\n", argv[2]); return 1; }
        uint8_t *m = slurp(argv[3], &n); int grow = !(argc >= 6 && !strcmp(argv[5], "still")); const bc_counts *cs = &C;
        if (!m || bc_send(&cs, 1, NULL, 0, grow, m, n, argv[4], &bits)) { fprintf(stderr, "cannot send\n"); return 1; }
        after = bc_state(&cs, 1);
        printf("%llu symbols -> %llu bits (%.3f per symbol)%s; read against state %016llx\n", (unsigned long long)n, (unsigned long long)bits,
               (double)bits / (double)n, grow ? ", growing" : "", (unsigned long long)after); return 0;
    }
    if (argc >= 5 && !strcmp(argv[1], "receive")) {           /* b receive counts.cnt in.bm out [still] */
        bc_counts C; uint64_t n, after; uint8_t *m; if (bc_open(&C, argv[2])) { fprintf(stderr, "cannot open %s\n", argv[2]); return 1; }
        const bc_counts *cs = &C; int grow = !(argc >= 6 && !strcmp(argv[5], "still")), rc = bc_receive(&cs, 1, NULL, 0, grow, argv[3], &m, &n);
        after = bc_state(&cs, 1);
        if (rc == -3) { fprintf(stderr, "refused: the message was read against another state\n"); return 3; }
        if (rc) { fprintf(stderr, "cannot receive (%d)\n", rc); return 1; }
        FILE *o = fopen(argv[4], "wb"); fwrite(m, 1, n, o); fclose(o);
        printf("%llu symbols received; read against state %016llx\n", (unsigned long long)n, (unsigned long long)after); return 0;
    }
    if (argc >= 6 && !strcmp(argv[1], "audit")) {             /* b audit whole.bin source "text" pos */
        b_whole W; if (openw(&W, argv[2])) return 1; uint64_t n; uint8_t *src = slurp(argv[3], &n);
        const uint8_t *q = (const uint8_t *)argv[4]; uint64_t qn = strlen(argv[4]), qp = (uint64_t)atoll(argv[5]); uint8_t sig[256];
        b_read(&W, q, qn, qp, sig); int mx = 0; for (int x = 0; x < 256; x++) if (sig[x] > mx) mx = sig[x];
        printf("at %llu of \"%s\":", (unsigned long long)qp, argv[4]); for (int x = 0; mx && x < 256; x++) if (sig[x] == mx) printf(" '%c'", x >= 32 && x < 127 ? x : '?'); printf("\n");
        uint64_t want[B_SHAPES]; int left = 0, need[B_SHAPES];
        for (int o = 0; o < B_SHAPES; o++) { int a, b; b_shape(o, &a, &b); want[o] = b_key(q, qn, qp, a, b); need[o] = 1; left++; }
        for (uint64_t t = 0; t < n && left; t++) for (int o = 0; o < B_SHAPES; o++) {
            if (!need[o] || sig[src[t]] != mx) continue;
            int a, b; b_shape(o, &a, &b); if (b_key(src, n, t, a, b) != want[o]) continue;
            printf("  observer %d before, %d after: returns at %llu: \"", a, b, (unsigned long long)t);
            for (uint64_t i = t >= 8 ? t - 8 : 0; i < t + 9 && i < n; i++) { if (i == t) putchar('['); putchar(src[i] >= 32 && src[i] < 127 ? src[i] : ' '); if (i == t) putchar(']'); }
            printf("\"\n"); need[o] = 0; left--;
        }
        return 0;
    }
    if (argc >= 6 && !strcmp(argv[1], "mediate")) {           /* b mediate X.bin Y.bin message prefix [condX] [condY] */
        b_whole X, Y; if (openw(&X, argv[2]) || openw(&Y, argv[3])) return 1;
        uint64_t n; uint8_t *m = slurp(argv[4], &n); b_cond cx = { 0, 1 }, cy = { 0, 1 };
        if (argc >= 7 && b_cond_parse(argv[6], &cx)) { fprintf(stderr, "condition: among:k or peak:k\n"); return 2; }
        if (argc >= 8 && b_cond_parse(argv[7], &cy)) { fprintf(stderr, "condition: among:k or peak:k\n"); return 2; }
        uint8_t *v = malloc(n ? n : 1); b_mediate(&X, cx, &Y, cy, m, n, v);
        uint64_t c[4] = { 0 }; for (uint64_t t = 0; t < n; t++) c[v[t]]++;
        char p[1024]; snprintf(p, sizeof p, "%s.received", argv[5]); FILE *r = fopen(p, "wb");
        for (uint64_t t = 0; t < n; t++) fputc(v[t] == 3 ? m[t] : 0, r);                       /* what did not pass: a gap */
        fclose(r); snprintf(p, sizeof p, "%s.remainder", argv[5]); r = fopen(p, "w");
        uint64_t spans = 0;
        for (uint64_t t = 0; t < n;) {
            if (v[t] == 3) { t++; continue; }
            uint64_t s = t; int who = 0; while (t < n && v[t] != 3) { who |= (~v[t]) & 3; t++; }
            fprintf(r, "%llu\t%llu\t%s\t", (unsigned long long)s, (unsigned long long)(t - s), who == 1 ? "sender" : who == 2 ? "receiver" : "both");
            for (uint64_t i = s; i < t; i++) { fputc(m[i] == '\n' ? ' ' : m[i], r); }
            fputc('\n', r); spans++;
        }
        fclose(r);
        printf("%llu symbols: pass %.2f%% | fail only the sender's definitions %.2f%% | only the receiver's %.2f%% | both %.2f%% | %llu spans returned\n",
               (unsigned long long)n, 100.0 * (double)c[3] / (double)n, 100.0 * (double)c[2] / (double)n, 100.0 * (double)c[1] / (double)n,
               100.0 * (double)c[0] / (double)n, (unsigned long long)spans);
        return 0;
    }
    fprintf(stderr, "b build stream out.bin | read whole.bin stream index.bin out.bin | merge A B out | diff A B out |\n"
                    "  apply A delta out | hash whole.bin | ask whole.bin \"text\" pos | beat <command> |\n"
                    "  count stream out.cnt | chash counts.cnt | send counts.cnt message out.bm [still] |\n"
                    "  receive counts.cnt in.bm out [still] | audit whole.bin source \"text\" pos |\n"
                    "  mediate X.bin Y.bin message prefix [among:k|peak:k] [among:k|peak:k]\n");
    return 2;
}
