/*
 * basm: the B assembly. Every instruction is one operation of the kernel; nothing else is defined.
 *   registers  W0..W7 wholes   S0..S7 streams   F the closure flag   R the symbol read (or -1)
 *   STREAM Sd "path"    a stream from a file          TEXT Sd "text"     a stream written out
 *   BUILD Wd Ss         a whole from a stream          WHOLE Wd "path"    open a whole   SAVE Ws "path"
 *   MERGE Wd Wa Wb      union, exact in any order      DIFF Wd Wa Wb      what Wa holds that Wb lacks
 *   READ Ws Sx pos      read the symbol at pos from its dot: F = 1 if any observer returns, R = the peak if single
 *   SAME Wa Wb          F = 1 if the two wholes are the same state (hash)
 *   COUNTS Cd Ss        how often each symbol followed each arriving view     CLOAD Cd "path"
 *   SEND Cs Ss "out"    only the remainder travels, both states growing   RECV Cs "in" Sd   F = 1 if accepted
 *   AUDIT Ws Ss Sx pos  where each observer of that symbol returns in source Ss
 *   COND Wn among|peak k  the condition this whole's system sets for reading a symbol
 *   MEDIATE Wx Wy Sm "prefix"   pass what closes under both conditions; F = 1 if all of it passed
 *   HASH Ws   PRINT "text"   SHOW    JMP L   JF L   JNF L   L:   HALT          ; comments
 */
#define _POSIX_C_SOURCE 200809L
#include "b.h"
#include "bc.h"
#include "bmed.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
typedef struct { uint8_t *s; uint64_t n; } stream;
static b_whole W[8]; static int Wset[8]; static b_cond Cond[8] = { {0,1},{0,1},{0,1},{0,1},{0,1},{0,1},{0,1},{0,1} }; static bc_counts C[8]; static stream S[8]; static int F = 0, R = -1;
static char *lines[4096]; static int nl = 0;
static int tok(char *l, char *t[8]) {
    int k = 0; char *p = l;
    while (*p && k < 8) {
        while (isspace((unsigned char)*p)) p++;
        if (!*p || *p == ';') break;
        if (*p == '"') { t[k++] = ++p; while (*p && *p != '"') p++; if (*p) *p++ = 0; }
        else { t[k++] = p; while (*p && !isspace((unsigned char)*p)) p++; if (*p) *p++ = 0; }
    }
    return k;
}
static int reg(const char *t, char c) { if (t[0] != c || t[1] < '0' || t[1] > '7' || t[2]) { fprintf(stderr, "bad register %s\n", t); exit(2); } return t[1] - '0'; }
static int label(const char *name) {
    for (int i = 0; i < nl; i++) { char b[256]; strncpy(b, lines[i], 255); b[255] = 0; char *t[8]; int k = tok(b, t);
        if (k == 1 && t[0][strlen(t[0]) - 1] == ':' && !strncmp(t[0], name, strlen(t[0]) - 1) && strlen(name) == strlen(t[0]) - 1) return i; }
    fprintf(stderr, "no label %s\n", name); exit(2);
}
static void setw(int d, b_whole *x) { if (Wset[d]) b_free(&W[d]); W[d] = *x; Wset[d] = 1; }
int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "basm program.b\n"); return 2; }
    FILE *f = fopen(argv[1], "r"); if (!f) { perror(argv[1]); return 1; }
    char buf[4096]; while (nl < 4096 && fgets(buf, sizeof buf, f)) lines[nl++] = strdup(buf); fclose(f);
    for (int pc = 0; pc < nl; pc++) {
        char b[4096]; strcpy(b, lines[pc]); char *t[8]; int k = tok(b, t); if (!k || t[0][strlen(t[0]) - 1] == ':') continue;
        const char *op = t[0];
        if (!strcmp(op, "STREAM")) { int d = reg(t[1], 'S'); FILE *g = fopen(t[2], "rb"); if (!g) { perror(t[2]); return 1; }
            fseek(g, 0, SEEK_END); long L = ftell(g); fseek(g, 0, SEEK_SET); S[d].s = malloc((size_t)L + 1); S[d].n = fread(S[d].s, 1, (size_t)L, g); fclose(g); }
        else if (!strcmp(op, "TEXT")) { int d = reg(t[1], 'S'); S[d].s = (uint8_t *)strdup(t[2]); S[d].n = strlen(t[2]); }
        else if (!strcmp(op, "BUILD")) { b_whole x; b_build(S[reg(t[2], 'S')].s, S[reg(t[2], 'S')].n, &x); setw(reg(t[1], 'W'), &x); }
        else if (!strcmp(op, "WHOLE")) { b_whole x; if (b_open(&x, t[2])) { fprintf(stderr, "cannot open %s\n", t[2]); return 1; } setw(reg(t[1], 'W'), &x); }
        else if (!strcmp(op, "SAVE")) b_save(&W[reg(t[1], 'W')], t[2]);
        else if (!strcmp(op, "MERGE") || !strcmp(op, "DIFF")) { b_whole x;
            if (op[0] == 'M') b_merge(&W[reg(t[2], 'W')], &W[reg(t[3], 'W')], &x); else b_diff(&W[reg(t[2], 'W')], &W[reg(t[3], 'W')], &x);
            setw(reg(t[1], 'W'), &x); }
        else if (!strcmp(op, "READ")) { uint8_t sig[256]; stream *x = &S[reg(t[2], 'S')];
            b_read(&W[reg(t[1], 'W')], x->s, x->n, (uint64_t)atoll(t[3]), sig);
            int mx = 0, cnt = 0, at = -1; for (int i = 0; i < 256; i++) if (sig[i] > mx) mx = sig[i];
            for (int i = 0; mx && i < 256; i++) if (sig[i] == mx) { cnt++; at = i; }
            F = mx > 0; R = cnt == 1 ? at : -1; }
        else if (!strcmp(op, "SAME")) F = b_hash(&W[reg(t[1], 'W')]) == b_hash(&W[reg(t[2], 'W')]);
        else if (!strcmp(op, "COUNTS")) bc_build(S[reg(t[2], 'S')].s, S[reg(t[2], 'S')].n, &C[reg(t[1], 'C')]);
        else if (!strcmp(op, "CLOAD")) { if (bc_open(&C[reg(t[1], 'C')], t[2])) { fprintf(stderr, "cannot open %s\n", t[2]); return 1; } }
        else if (!strcmp(op, "SEND")) { uint64_t bits, after; stream *x = &S[reg(t[2], 'S')];
            const bc_counts *cs = &C[reg(t[1], 'C')]; bc_send(&cs, 1, NULL, 0, 1, x->s, x->n, t[3], &bits); after = bc_state(&cs, 1);
            printf("sent %llu symbols in %llu bits; read against state %016llx\n", (unsigned long long)x->n, (unsigned long long)bits, (unsigned long long)after); }
        else if (!strcmp(op, "RECV")) { uint64_t n, after; uint8_t *m; const bc_counts *cs = &C[reg(t[1], 'C')]; int rc = bc_receive(&cs, 1, NULL, 0, 1, t[2], &m, &n); after = bc_state(&cs, 1);
            F = rc == 0; if (F) { int d = reg(t[3], 'S'); S[d].s = m; S[d].n = n;
                printf("received %llu symbols; read against state %016llx\n", (unsigned long long)n, (unsigned long long)after); } }
        else if (!strcmp(op, "AUDIT")) { uint8_t sig[256]; stream *src = &S[reg(t[2], 'S')], *q = &S[reg(t[3], 'S')]; uint64_t qp = (uint64_t)atoll(t[4]);
            b_whole *w = &W[reg(t[1], 'W')]; b_read(w, q->s, q->n, qp, sig); int mx = 0; for (int i = 0; i < 256; i++) if (sig[i] > mx) mx = sig[i];
            for (int o = 0; o < B_SHAPES; o++) { int a, bb; b_shape(o, &a, &bb); uint64_t want = b_key(q->s, q->n, qp, a, bb);
                for (uint64_t u = 0; u < src->n; u++) if (sig[src->s[u]] == mx && mx && b_key(src->s, src->n, u, a, bb) == want) {
                    printf("  observer %d before, %d after: returns at %llu\n", a, bb, (unsigned long long)u); break; } } }
        else if (!strcmp(op, "COND")) { int d = reg(t[1], 'W'); Cond[d].peak = !strcmp(t[2], "peak"); Cond[d].k = k > 3 ? atoi(t[3]) : 1; }
        else if (!strcmp(op, "MEDIATE")) { int x = reg(t[1], 'W'), y = reg(t[2], 'W'); stream *m = &S[reg(t[3], 'S')];
            uint8_t *v = malloc(m->n ? m->n : 1); b_mediate(&W[x], Cond[x], &W[y], Cond[y], m->s, m->n, v);
            uint64_t pass = 0; char p[1024]; snprintf(p, sizeof p, "%s.received", t[4]); FILE *r = fopen(p, "wb");
            for (uint64_t u = 0; u < m->n; u++) { pass += v[u] == 3; fputc(v[u] == 3 ? m->s[u] : 0, r); } fclose(r);
            F = pass == m->n; printf("mediated %llu symbols: %llu pass\n", (unsigned long long)m->n, (unsigned long long)pass); free(v); }
        else if (!strcmp(op, "HASH")) printf("%016llx\n", (unsigned long long)b_hash(&W[reg(t[1], 'W')]));
        else if (!strcmp(op, "PRINT")) printf("%s\n", t[1]);
        else if (!strcmp(op, "SHOW")) { if (R >= 0) printf("read '%c'\n", R >= 32 && R < 127 ? R : '?'); else printf(F ? "read: several\n" : "read: nothing returns\n"); }
        else if (!strcmp(op, "JMP")) pc = label(t[1]);
        else if (!strcmp(op, "JF")) { if (F) pc = label(t[1]); }
        else if (!strcmp(op, "JNF")) { if (!F) pc = label(t[1]); }
        else if (!strcmp(op, "HALT")) break;
        else { fprintf(stderr, "line %d: no instruction %s\n", pc + 1, op); return 2; }
    }
    return 0;
}
