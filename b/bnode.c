/*
 * Nodes. A store is a directory of sources, each a count file named by its own hash. A state is the set of sources it
 * holds. Two nodes sync by sending each other only the sources the other lacks (a union: exact, any order, twice
 * changes nothing), then a message travels as its remainder against the shared state; afterwards both add the message
 * as a new source, so their states stay the same by construction.
 *   b store add STORE text        add a text as a source
 *   b store state STORE           the state's name and its sources
 *   b node serve PORT STORE OUT   wait for one peer; sync; receive messages into OUT
 *   b node sync HOST PORT STORE   connect, sync, leave
 *   b node send HOST PORT STORE message    connect, sync, send only the remainder, compare states
 */
#define _POSIX_C_SOURCE 200809L
#include "bc.h"
#include "sha256.h"
#include "ed25519.h"
#include <sys/stat.h>
#include <errno.h>
#include <sys/select.h>
#include <netdb.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <time.h>

#define MAXSRC 4096
typedef struct { int n; uint64_t id[MAXSRC]; bc_counts c[MAXSRC]; const bc_counts *p[MAXSRC]; bc_text x[MAXSRC]; char dir[512]; } store;
static uint8_t *slurp(const char *path, uint64_t *n);

static int store_load(store *S, const char *dir) {
    memset(S, 0, sizeof *S); snprintf(S->dir, sizeof S->dir, "%s", dir);
    DIR *d = opendir(dir); if (!d) return -1; struct dirent *e;
    while ((e = readdir(d)) && S->n < MAXSRC) {
        size_t L = strlen(e->d_name); if (L != 20 || strcmp(e->d_name + 16, ".cnt")) continue;
        char path[1024]; snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (bc_open(&S->c[S->n], path)) continue;
        uint64_t id = bc_hash(&S->c[S->n]);
        if (strtoull(e->d_name, NULL, 16) != id) { fprintf(stderr, "skipping %s: its content does not match its name\n", e->d_name); continue; }
        char tp[1024]; uint64_t tn = 0; snprintf(tp, sizeof tp, "%s/%016llx.txt", dir, (unsigned long long)id);
        uint8_t *txt = slurp(tp, &tn); if (txt) bc_text_index(&S->x[S->n], txt, tn); else memset(&S->x[S->n], 0, sizeof S->x[S->n]);
        S->id[S->n] = id; S->p[S->n] = &S->c[S->n]; S->n++;
    }
    closedir(d);
    /* sources in ascending order of their names: every node searches held texts in the same order */
    for (int i = 1; i < S->n; i++) for (int j = i; j > 0 && S->id[j - 1] > S->id[j]; j--) {
        uint64_t ti = S->id[j]; S->id[j] = S->id[j - 1]; S->id[j - 1] = ti;
        bc_counts tc = S->c[j]; S->c[j] = S->c[j - 1]; S->c[j - 1] = tc;
        bc_text tx = S->x[j]; S->x[j] = S->x[j - 1]; S->x[j - 1] = tx;
    }
    for (int i = 0; i < S->n; i++) S->p[i] = &S->c[i];
    return 0;
}
static uint8_t *slurp(const char *path, uint64_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *s = malloc((size_t)L + 1); *n = fread(s, 1, (size_t)L, f); fclose(f); return s;
}
static uint64_t add_source(const char *dir, const uint8_t *s, uint64_t n) {
    bc_counts C; if (bc_build(s, n, &C)) return 0; uint64_t id = bc_hash(&C);
    char path[1024]; snprintf(path, sizeof path, "%s/%016llx.cnt", dir, (unsigned long long)id); bc_save(&C, path);
    snprintf(path, sizeof path, "%s/%016llx.txt", dir, (unsigned long long)id); FILE *f = fopen(path, "wb"); fwrite(s, 1, n, f); fclose(f);
    return id;
}
/* ---- the wire ---- */
static int wr(int fd, const void *b, size_t n) { const char *p = b; while (n) { ssize_t k = write(fd, p, n); if (k <= 0) return -1; p += k; n -= (size_t)k; } return 0; }
static int rd(int fd, void *b, size_t n) { char *p = b; while (n) { ssize_t k = read(fd, p, n); if (k <= 0) return -1; p += k; n -= (size_t)k; } return 0; }
static uint64_t sent_bytes = 0;
static int send_hello(int fd, const store *S) { uint32_t n = (uint32_t)S->n; sent_bytes += 4 + 8 * n; return wr(fd, &n, 4) || wr(fd, S->id, 8 * (size_t)n); }
static int recv_hello(int fd, uint64_t *ids, uint32_t *n) { return rd(fd, n, 4) || *n > MAXSRC || rd(fd, ids, 8 * (size_t)*n); }
static int send_missing(int fd, const store *S, const uint64_t *theirs, uint32_t nt, int *count) {
    *count = 0;
    for (int i = 0; i < S->n; i++) {
        int found = 0; for (uint32_t j = 0; j < nt; j++) if (theirs[j] == S->id[i]) found = 1;
        if (found) continue;
        char path[1024]; snprintf(path, sizeof path, "%s/%016llx.txt", S->dir, (unsigned long long)S->id[i]);
        uint64_t len; uint8_t *b = slurp(path, &len);
        if (wr(fd, &S->id[i], 8) || wr(fd, &len, 8) || wr(fd, b, len)) return -1;
        sent_bytes += 16 + len; free(b); (*count)++;
    }
    uint64_t end = 0; sent_bytes += 8; return wr(fd, &end, 8);
}
static int recv_sources(int fd, const char *dir, int *count) {
    *count = 0;
    for (;;) {
        uint64_t id, len; if (rd(fd, &id, 8)) return -1; if (!id) return 0; if (rd(fd, &len, 8)) return -1;
        uint8_t *b = malloc(len ? len : 1); if (rd(fd, b, len)) return -1;
        bc_counts C; if (bc_build(b, len, &C) || bc_hash(&C) != id) { fprintf(stderr, "a source arrived whose text does not give its name: refused\n"); free(b); continue; }
        add_source(dir, b, len); free(b); (*count)++;
    }
}
static int sync_as(int fd, store *S, int client) {
    uint64_t theirs[MAXSRC]; uint32_t nt; int out = 0, in = 0;
    if (client) { if (send_hello(fd, S) || recv_hello(fd, theirs, &nt) || send_missing(fd, S, theirs, nt, &out) || recv_sources(fd, S->dir, &in)) return -1; }
    else { if (recv_hello(fd, theirs, &nt) || send_hello(fd, S) || recv_sources(fd, S->dir, &in) || send_missing(fd, S, theirs, nt, &out)) return -1; }
    char dir[512]; snprintf(dir, sizeof dir, "%s", S->dir); store_load(S, dir);
    printf("  synced: sent %d sources, received %d; state %016llx (%d sources)\n", out, in, (unsigned long long)bc_state(S->p, S->n), S->n);
    return 0;
}

/* ---- releases: B carrying its own code ----
   A release is a manifest, itself a source:  "B release 1" / "parent <sha256|none>" / "file <sha256> <source> <size> <path>"...
   Its SHA-256 is the release's name. Files travel as sources; every file is checked against the manifest on checkout. */
typedef struct { char path[512]; } fpath;
static void sign_release(const char *dir, const uint8_t *man, uint64_t mn, const char *name);
static void node_id(const char *dir, char id[65]);
static int unhex(const char *h, uint8_t *o, int n);
static void walk(const char *root, const char *rel, fpath **v, int *n, int *cap) {
    char dir[1024]; snprintf(dir, sizeof dir, "%s%s%s", root, *rel ? "/" : "", rel);
    DIR *d = opendir(dir); if (!d) return; struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char r[512], full[1024]; snprintf(r, sizeof r, "%s%s%s", rel, *rel ? "/" : "", e->d_name); snprintf(full, sizeof full, "%s/%s", root, r);
        struct stat st; if (stat(full, &st)) continue;
        if (S_ISDIR(st.st_mode)) walk(root, r, v, n, cap);
        else if (S_ISREG(st.st_mode)) { if (*n == *cap) { *cap = *cap ? *cap * 2 : 64; *v = realloc(*v, (size_t)*cap * sizeof **v); } snprintf((*v)[(*n)++].path, 512, "%s", r); }
    }
    closedir(d);
}
static int pathcmp(const void *a, const void *b) { return strcmp(((const fpath *)a)->path, ((const fpath *)b)->path); }
static int mkdirs(const char *path) {                          /* every directory above a file */
    char t[1024]; snprintf(t, sizeof t, "%s", path);
    for (char *p = t + 1; *p; p++) if (*p == '/') { *p = 0; if (mkdir(t, 0755) && errno != EEXIST) return -1; *p = '/'; }
    return 0;
}
static uint8_t *source_text(const char *dir, uint64_t id, uint64_t *n) {
    char p[1024]; snprintf(p, sizeof p, "%s/%016llx.txt", dir, (unsigned long long)id); return slurp(p, n);
}
static int is_manifest(const uint8_t *s, uint64_t n) { return n >= 12 && !memcmp(s, "B release 1\n", 12); }
/* find a release by a prefix of its name; returns its manifest text */
static uint8_t *find_release(const store *S, const char *prefix, uint64_t *mn, char name[65]) {
    for (int i = 0; i < S->n; i++) {
        uint64_t n; uint8_t *t = source_text(S->dir, S->id[i], &n); if (!t) continue;
        if (is_manifest(t, n)) { sha256_hex(t, n, name); if (!strncmp(name, prefix, strlen(prefix))) { *mn = n; return t; } }
        free(t);
    }
    return NULL;
}
static int checkout(const store *S, const uint8_t *man, uint64_t mn, const char *out, int *files) {
    char *m = malloc(mn + 1); memcpy(m, man, mn); m[mn] = 0; *files = 0; int bad = 0;
    for (char *line = strtok(m, "\n"); line; line = strtok(NULL, "\n")) {
        char hex[65], path[512]; unsigned long long id, size;
        if (sscanf(line, "file %64s %llx %llu %511[^\n]", hex, &id, &size, path) != 4) continue;
        uint64_t n; uint8_t *t = source_text(S->dir, (uint64_t)id, &n); char got[65];
        if (!t) { fprintf(stderr, "  missing: %s\n", path); bad++; continue; }
        sha256_hex(t, n, got);
        if (strcmp(got, hex) || n != size) { fprintf(stderr, "  does not match the manifest: %s\n", path); bad++; free(t); continue; }
        char full[1024]; snprintf(full, sizeof full, "%s/%s", out, path); mkdirs(full);
        FILE *f = fopen(full, "wb"); fwrite(t, 1, n, f); fclose(f); free(t); (*files)++;
    }
    free(m); return bad;
}
static int release_main(int argc, char **argv) {
    static store S;
    if (argc >= 4 && !strcmp(argv[1], "release")) {           /* b release STORE DIR [PARENT] */
        mkdir(argv[2], 0755); fpath *v = NULL; int nf = 0, cap = 0; walk(argv[3], "", &v, &nf, &cap); qsort(v, (size_t)nf, sizeof *v, pathcmp);
        size_t mcap = 4096 + (size_t)nf * 700, ml = 0; char *man = malloc(mcap);
        ml += (size_t)sprintf(man + ml, "B release 1\nparent %s\n", argc >= 5 ? argv[4] : "none");
        for (int i = 0; i < nf; i++) {
            char full[1024]; snprintf(full, sizeof full, "%s/%s", argv[3], v[i].path); uint64_t n; uint8_t *t = slurp(full, &n); if (!t) continue;
            char hex[65]; sha256_hex(t, n, hex); uint64_t id = add_source(argv[2], t, n);
            ml += (size_t)sprintf(man + ml, "file %s %016llx %llu %s\n", hex, (unsigned long long)id, (unsigned long long)n, v[i].path); free(t);
        }
        char name[65]; sha256_hex((uint8_t *)man, ml, name); add_source(argv[2], (uint8_t *)man, ml);
        sign_release(argv[2], (uint8_t *)man, ml, name); char me[65]; node_id(argv[2], me);
        printf("release %s: %d files, signed by @%.12s\n", name, nf, me); return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "releases")) {           /* b releases STORE */
        if (store_load(&S, argv[2])) { perror(argv[2]); return 1; }
        for (int i = 0; i < S.n; i++) {
            uint64_t n; uint8_t *t = source_text(S.dir, S.id[i], &n); if (!t || !is_manifest(t, n)) { free(t); continue; }
            char name[65], parent[80] = "?"; sha256_hex(t, n, name); sscanf((char *)t + 12, "parent %79s", parent);
            int files = 0; for (uint64_t k = 0; k + 5 < n; k++) if (t[k] == '\n' && !memcmp(t + k + 1, "file ", 5)) files++;
            printf("%s  %d files  parent %.16s", name, files, parent);
            int sigs = 0;
            for (int j = 0; j < S.n; j++) {
                uint64_t sn; uint8_t *st = source_text(S.dir, S.id[j], &sn); char of[80], by[80], sg[160];
                if (st && sn > 8 && !memcmp(st, "B sig 1\n", 8) && sscanf((char *)st + 8, "of %79s by %79s sig %159s", of, by, sg) == 3 && !strcmp(of, name)) {
                    uint8_t pk[32], sig[64]; int ok = !unhex(by, pk, 32) && !unhex(sg, sig, 64) && ed25519_verify(sig, t, n, pk);
                    printf("  signed by @%.12s %s", by, ok ? "(valid)" : "(NOT VALID)"); sigs++;
                }
                free(st);
            }
            if (!sigs) printf("  unsigned");
            printf("\n"); free(t);
        }
        return 0;
    }
    if (argc >= 5 && (!strcmp(argv[1], "checkout") || !strcmp(argv[1], "rebuild"))) {   /* b checkout|rebuild STORE NAME OUT */
        if (store_load(&S, argv[2])) { perror(argv[2]); return 1; }
        uint64_t mn; char name[65]; uint8_t *man = find_release(&S, argv[3], &mn, name);
        if (!man) { fprintf(stderr, "no release %s in %s\n", argv[3], argv[2]); return 1; }
        mkdir(argv[4], 0755); int files, bad = checkout(&S, man, mn, argv[4], &files);
        printf("release %.16s: %d files checked out and matched the manifest%s\n", name, files, bad ? "; SOME DID NOT" : "");
        if (bad) return 1;
        if (!strcmp(argv[1], "rebuild")) {
            char cmd[1200]; snprintf(cmd, sizeof cmd, "make -s -C '%s' >/dev/null 2>&1", argv[4]);
            if (system(cmd)) { fprintf(stderr, "build failed\n"); return 1; }
            const char *bins[] = { "b", "basm" };
            for (int i = 0; i < 2; i++) { char p[1024]; snprintf(p, sizeof p, "%s/%s", argv[4], bins[i]); uint64_t n; uint8_t *t = slurp(p, &n); char h[65];
                if (t) { sha256_hex(t, n, h); printf("  built %-5s %s (%llu bytes)\n", bins[i], h, (unsigned long long)n); free(t); } }
        }
        return 0;
    }
    return -1;
}

/* ---- meeting: the one act between equal nodes ----
   A node decides for itself whether to listen (and for how long) and whom to reach. Once two meet, each does the same:
   says who it is, where it can be reached if it chooses, the peers it knows and the sources it holds; then each sends
   what the other lacks, as remainder against the sources both already hold. The lower id sends first: a rule on
   content, not a role. Mail is a source like any other, so it travels with whoever meets. */
typedef struct { char id[65]; char addr[96]; } peer;
static void tohex(const uint8_t *d, int n, char *o) { for (int i = 0; i < n; i++) sprintf(o + 2 * i, "%02x", d[i]); o[2 * n] = 0; }
static int unhex(const char *h, uint8_t *o, int n) { for (int i = 0; i < n; i++) if (sscanf(h + 2 * i, "%2hhx", &o[i]) != 1) return -1; return 0; }
/* a node's key: its secret stays in its store (readable only by its owner); its public key is its id */
static void node_key(const char *dir, uint8_t seed[32], uint8_t pk[32]) {
    char p[1024]; snprintf(p, sizeof p, "%s/node.key", dir); FILE *f = fopen(p, "r"); char h[80];
    if (f && fscanf(f, "%64s", h) == 1 && !unhex(h, seed, 32)) { fclose(f); ed25519_public(pk, seed); return; }
    if (f) fclose(f);
    FILE *r = fopen("/dev/urandom", "rb"); if (!r || fread(seed, 1, 32, r) != 32) { fprintf(stderr, "no randomness\n"); exit(1); } fclose(r);
    mkdir(dir, 0755); f = fopen(p, "w"); tohex(seed, 32, h); fprintf(f, "%s\n", h); fclose(f); chmod(p, 0600);
    ed25519_public(pk, seed);
}
static void node_id(const char *dir, char id[65]) {
    uint8_t seed[32], pk[32]; node_key(dir, seed, pk); tohex(pk, 32, id);
    char p[1024]; snprintf(p, sizeof p, "%s/node.id", dir); FILE *f = fopen(p, "w"); if (f) { fprintf(f, "%s\n", id); fclose(f); }
}
/* a signature is a source: "B sig 1\nof <release name>\nby <public key>\nsig <signature of the manifest>\n" */
static void sign_release(const char *dir, const uint8_t *man, uint64_t mn, const char *name) {
    uint8_t seed[32], pk[32], sig[64]; node_key(dir, seed, pk); ed25519_sign(sig, man, mn, seed, pk);
    char by[65], sh[129], t[512]; tohex(pk, 32, by); tohex(sig, 64, sh);
    int k = snprintf(t, sizeof t, "B sig 1\nof %s\nby %s\nsig %s\n", name, by, sh); add_source(dir, (uint8_t *)t, (uint64_t)k);
}
static int read_peers(const char *dir, peer *P, int max) {
    char p[1024]; snprintf(p, sizeof p, "%s/peers.txt", dir); FILE *f = fopen(p, "r"); int n = 0; if (!f) return 0;
    while (n < max && fscanf(f, "%64s %95s", P[n].id, P[n].addr) == 2) n++;
    fclose(f); return n;
}
static void write_peers(const char *dir, const peer *P, int n) {
    char p[1024]; snprintf(p, sizeof p, "%s/peers.txt", dir); FILE *f = fopen(p, "w");
    for (int i = 0; i < n; i++) fprintf(f, "%s %s\n", P[i].id, P[i].addr[0] ? P[i].addr : "-");
    fclose(f);
}
static int add_peer(peer *P, int n, int max, const char *id, const char *addr, const char *self) {
    if (!strcmp(id, self)) return n;
    for (int i = 0; i < n; i++) if (!strcmp(P[i].id, id)) { if (addr[0] && strcmp(addr, "-")) snprintf(P[i].addr, 96, "%s", addr); return n; }
    if (n < max) { snprintf(P[n].id, 65, "%s", id); snprintf(P[n].addr, 96, "%s", addr[0] ? addr : "-"); n++; }
    return n;
}
#define MAXPEERS 1024
typedef struct { uint64_t wire; int got, gave; } tally;
static int meet_on(int fd, const char *dir, const char *myaddr, tally *T) {
    static store S; store_load(&S, dir); char me[65]; node_id(dir, me);
    static peer P[MAXPEERS], Q[MAXPEERS]; int np = read_peers(dir, P, MAXPEERS);
    /* 1. who each is, where it can be reached, whom it knows, what it holds: small, both write then read */
    char addr[96] = { 0 }; snprintf(addr, 96, "%s", myaddr ? myaddr : "");
    uint32_t k = (uint32_t)np, ns = (uint32_t)S.n;
    uint8_t mine[32], theirs_n[32]; FILE *rnd = fopen("/dev/urandom", "rb"); if (!rnd || fread(mine, 1, 32, rnd) != 32) return -1; fclose(rnd);
    const char *claim = getenv("B_CLAIM"); if (claim) snprintf(me, 65, "%s", claim);      /* only for testing an impostor */
    if (wr(fd, mine, 32) || rd(fd, theirs_n, 32)) return -1;
    if (wr(fd, me, 64) || wr(fd, addr, 96) || wr(fd, &k, 4) || wr(fd, P, sizeof(peer) * k) || wr(fd, &ns, 4) || wr(fd, S.id, 8 * ns)) return -1;
    T->wire += 168 + sizeof(peer) * k + 8 * ns;
    char them[65] = { 0 }, taddr[96]; uint32_t tk, tn; static uint64_t tid[MAXSRC];
    if (rd(fd, them, 64) || rd(fd, taddr, 96) || rd(fd, &tk, 4) || tk > MAXPEERS || rd(fd, Q, sizeof(peer) * tk) || rd(fd, &tn, 4) || tn > MAXSRC || rd(fd, tid, 8 * tn)) return -1;
    them[64] = 0; taddr[95] = 0;
    {   /* each proves it holds the key behind the id it claims: it signs the other's challenge with both ids */
        uint8_t seed[32], pk[32], sig[64], their_sig[64], msg[160]; node_key(dir, seed, pk);
        memcpy(msg, theirs_n, 32); memcpy(msg + 32, me, 64); memcpy(msg + 96, them, 64); ed25519_sign(sig, msg, 160, seed, pk);
        if (wr(fd, sig, 64) || rd(fd, their_sig, 64)) return -1;
        memcpy(msg, mine, 32); memcpy(msg + 32, them, 64); memcpy(msg + 96, me, 64);
        uint8_t tpk[32]; if (unhex(them, tpk, 32) || !ed25519_verify(their_sig, msg, 160, tpk)) {
            printf("  @%.12s could not prove it holds the key for the id it claims: meeting stopped\n", them); return -1; }
    }
    /* 2. what both hold: the state every remainder is read against, the same on both sides */
    static const bc_counts *ic[MAXSRC]; static bc_text ix[MAXSRC]; int ni = 0;
    for (int i = 0; i < S.n; i++) for (uint32_t j = 0; j < tn; j++) if (tid[j] == S.id[i]) { ic[ni] = S.p[i]; ix[ni] = S.x[i]; ni++; break; }
    /* 3. each sends what the other lacks; the lower id first */
    int first = strcmp(me, them) < 0;
    for (int round = 0; round < 2; round++) {
        if ((round == 0) == first) {                           /* my turn to give */
            for (int i = 0; i < S.n; i++) {
                int held = 0; for (uint32_t j = 0; j < tn; j++) if (tid[j] == S.id[i]) { held = 1; break; }
                if (held) continue;
                uint64_t n, bits, len; uint8_t *t = source_text(dir, S.id[i], &n); if (!t) continue;
                char tmp[1024]; snprintf(tmp, sizeof tmp, "%s/out.bm", dir);
                bc_send(ic, ni, ix, ni, 1, t, n, tmp, &bits); free(t);
                uint8_t *b = slurp(tmp, &len); remove(tmp);
                if (wr(fd, &S.id[i], 8) || wr(fd, &len, 8) || wr(fd, b, len)) return -1;
                T->wire += 16 + len; T->gave++; free(b);
            }
            uint64_t end = 0; if (wr(fd, &end, 8)) return -1; T->wire += 8;
        } else {                                               /* my turn to take */
            for (;;) {
                uint64_t id, len; if (rd(fd, &id, 8)) return -1; if (!id) break; if (rd(fd, &len, 8)) return -1;
                uint8_t *b = malloc(len ? len : 1); if (rd(fd, b, len)) return -1;
                char tmp[1024]; snprintf(tmp, sizeof tmp, "%s/in.bm", dir); FILE *f = fopen(tmp, "wb"); fwrite(b, 1, len, f); fclose(f); free(b);
                uint8_t *m; uint64_t mn; int rc = bc_receive(ic, ni, ix, ni, 1, tmp, &m, &mn); remove(tmp);
                if (rc) { fprintf(stderr, "  a remainder that does not read against our shared state: refused\n"); continue; }
                bc_counts C; if (bc_build(m, mn, &C) || bc_hash(&C) != id) { fprintf(stderr, "  a source that does not give its name: refused\n"); free(m); continue; }
                add_source(dir, m, mn); free(m); T->got++;
            }
        }
    }
    /* 4. each leaves knowing everyone the other knew */
    np = add_peer(P, np, MAXPEERS, them, taddr, me);
    for (uint32_t i = 0; i < tk; i++) np = add_peer(P, np, MAXPEERS, Q[i].id, Q[i].addr, me);
    write_peers(dir, P, np);
    printf("  met @%.12s (proved): gave %d, got %d sources; %llu bytes from me on the wire; I now know %d peers\n",
           them, T->gave, T->got, (unsigned long long)T->wire, np);
    return 0;
}

/* ---- the network, as each node chooses it ---- */
static void split_hostport(const char *s, char *host, size_t hn, char *port, size_t pn) {   /* host:port, [v6]:port, or port */
    const char *c;
    if (s[0] == '[' && (c = strchr(s, ']'))) { snprintf(host, hn, "%.*s", (int)(c - s - 1), s + 1); snprintf(port, pn, "%s", c[1] == ':' ? c + 2 : ""); return; }
    if ((c = strrchr(s, ':')) && strchr(s, ':') == c) { snprintf(host, hn, "%.*s", (int)(c - s), s); snprintf(port, pn, "%s", c + 1); return; }
    host[0] = 0; snprintf(port, pn, "%s", s);
}
static void timeouts(int fd, int secs) { struct timeval tv = { secs, 0 }; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv); }
static int reach_peer(const char *where, int secs) {          /* -1 if not there now */
    char host[256], port[16]; split_hostport(where, host, sizeof host, port, sizeof port);
    struct addrinfo hints = { 0 }, *res, *a; hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host[0] ? host : "localhost", port, &hints, &res)) return -1;
    int fd = -1;
    for (a = res; a; a = a->ai_next) {
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol); if (fd < 0) continue;
        int fl = fcntl(fd, F_GETFL, 0); fcntl(fd, F_SETFL, fl | O_NONBLOCK);
        int rc = connect(fd, a->ai_addr, a->ai_addrlen);
        if (rc && errno == EINPROGRESS) {
            fd_set w; FD_ZERO(&w); FD_SET(fd, &w); struct timeval tv = { secs, 0 }; int err = 0; socklen_t el = sizeof err;
            rc = select(fd + 1, NULL, &w, NULL, &tv) == 1 && !getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el) && !err ? 0 : -1;
        }
        if (!rc) { fcntl(fd, F_SETFL, fl); timeouts(fd, 60); break; }
        close(fd); fd = -1;
    }
    freeaddrinfo(res); return fd;
}
static int listen_at(const char *where) {                     /* PORT (every interface: v6 and v4 together, else v4) or ADDR:PORT */
    char host[256], port[16]; split_hostport(where, host, sizeof host, port, sizeof port);
    int fams[2] = { host[0] ? AF_UNSPEC : AF_INET6, AF_INET };
    for (int f = 0; f < (host[0] ? 1 : 2); f++) {
        struct addrinfo hints = { 0 }, *res, *a; hints.ai_family = fams[f]; hints.ai_socktype = SOCK_STREAM; hints.ai_flags = AI_PASSIVE;
        if (getaddrinfo(host[0] ? host : NULL, port, &hints, &res)) continue;
        for (a = res; a; a = a->ai_next) {
            int ls = socket(a->ai_family, a->ai_socktype, a->ai_protocol); if (ls < 0) continue;
            int one = 1, zero = 0; setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
            if (a->ai_family == AF_INET6) setsockopt(ls, IPPROTO_IPV6, IPV6_V6ONLY, &zero, sizeof zero);
            if (!bind(ls, a->ai_addr, a->ai_addrlen) && !listen(ls, 16)) { freeaddrinfo(res); return ls; }
            close(ls);
        }
        freeaddrinfo(res);
    }
    return -1;
}
static void own_address(char *out, size_t n, const char *port) {   /* the address this machine faces outward with; no packet is sent */
    int fd = socket(AF_INET, SOCK_DGRAM, 0); struct sockaddr_in a = { 0 }; a.sin_family = AF_INET; a.sin_port = htons(9);
    inet_pton(AF_INET, "192.0.2.1", &a.sin_addr); struct sockaddr_in me; socklen_t l = sizeof me; char ip[64] = "127.0.0.1";
    if (fd >= 0 && !connect(fd, (struct sockaddr *)&a, sizeof a) && !getsockname(fd, (struct sockaddr *)&me, &l)) inet_ntop(AF_INET, &me.sin_addr, ip, sizeof ip);
    if (fd >= 0) close(fd);
    snprintf(out, n, "%s:%s", ip, port);
}
static int meet_main(int argc, char **argv) {
    /* b meet STORE [--listen [ADDR:]PORT --for SECONDS] [--as HOST:PORT] [--reach HOST:PORT]... [--reach-known] */
    const char *dir = argv[2], *lis = NULL, *as = NULL; int secs = 0, known = 0; const char *reach[64]; int nr = 0;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--listen") && i + 1 < argc) lis = argv[++i];
        else if (!strcmp(argv[i], "--for") && i + 1 < argc) secs = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--as") && i + 1 < argc) as = argv[++i];
        else if (!strcmp(argv[i], "--reach") && i + 1 < argc && nr < 64) reach[nr++] = argv[++i];
        else if (!strcmp(argv[i], "--reach-known")) known = 1;
    }
    mkdir(dir, 0755); char me[65]; node_id(dir, me); char myaddr[256] = "";
    if (lis) { if (as) snprintf(myaddr, sizeof myaddr, "%s", as);
               else { char h[256], p[16]; split_hostport(lis, h, sizeof h, p, sizeof p); if (h[0] && strcmp(h, "0.0.0.0") && strcmp(h, "::")) snprintf(myaddr, sizeof myaddr, "%s", lis); else own_address(myaddr, sizeof myaddr, p); } }
    printf("node %.12s (%s%s)\n", me, lis ? "reachable while it chooses, as " : "not listening", lis ? myaddr : "");
    if (known) { static peer P[MAXPEERS]; int np = read_peers(dir, P, MAXPEERS); for (int i = 0; i < np && nr < 64; i++) if (strcmp(P[i].addr, "-")) reach[nr++] = strdup(P[i].addr); }
    for (int i = 0; i < nr; i++) {
        int fd = reach_peer(reach[i], 5); if (fd < 0) { printf("  %s is not there now\n", reach[i]); continue; }
        tally T = { 0, 0, 0 }; if (meet_on(fd, dir, myaddr, &T)) printf("  the meeting with %s ended early\n", reach[i]); close(fd);
    }
    if (lis && secs > 0) {
        int ls = listen_at(lis); if (ls < 0) { fprintf(stderr, "cannot listen at %s\n", lis); return 1; }
        time_t until = time(NULL) + secs;
        while (time(NULL) < until) {
            fd_set r; FD_ZERO(&r); FD_SET(ls, &r); struct timeval tv = { 1, 0 };
            if (select(ls + 1, &r, NULL, NULL, &tv) <= 0) continue;
            int fd = accept(ls, NULL, NULL); if (fd < 0) continue; timeouts(fd, 60);
            tally T = { 0, 0, 0 }; if (meet_on(fd, dir, myaddr, &T)) printf("  a meeting ended early\n"); close(fd);
        }
        close(ls); printf("node %.12s stops listening, as it decided\n", me);
    }
    return 0;
}
static int mail_main(int argc, char **argv) {
    char me[65]; node_id(argv[2], me);
    if (!strcmp(argv[1], "mail") && argc >= 5) {               /* b mail STORE @TO file */
        uint64_t n; uint8_t *body = slurp(argv[4], &n); if (!body) { perror(argv[4]); return 1; }
        const char *to = argv[3][0] == '@' ? argv[3] + 1 : argv[3];
        uint8_t *signed_part = malloc(n + 300); int sk = sprintf((char *)signed_part, "to %s\nfrom %s\n\n", to, me); memcpy(signed_part + sk, body, n);
        uint8_t seed[32], pk[32], sig[64]; node_key(argv[2], seed, pk); ed25519_sign(sig, signed_part, (uint64_t)sk + n, seed, pk); char sh[129]; tohex(sig, 64, sh);
        uint8_t *t = malloc(n + 600); int k = sprintf((char *)t, "B mail 2\nto %s\nfrom %s\nsig %s\n\n", to, me, sh);
        memcpy(t + k, body, n); uint64_t id = add_source(argv[2], t, (uint64_t)k + n); free(signed_part);
        printf("mail to @%.12s held as source %016llx; it travels with whoever meets\n", to, (unsigned long long)id); return 0;
    }
    if (!strcmp(argv[1], "inbox")) {                            /* b inbox STORE */
        static store S; store_load(&S, argv[2]); int k = 0;
        for (int i = 0; i < S.n; i++) {
            uint64_t n; uint8_t *t = source_text(S.dir, S.id[i], &n); if (!t) continue;
            char to[80] = "", from[80] = "", sg[160] = "";
            if (n > 9 && !memcmp(t, "B mail 2\n", 9) && sscanf((char *)t + 9, "to %79s from %79s sig %159s", to, from, sg) == 3 && !strncmp(me, to, strlen(to))) {
                char *body = strstr((char *)t, "\n\n"); uint64_t bl = body ? n - (uint64_t)(body + 2 - (char *)t) : 0;
                uint8_t *sp = malloc(bl + 300); int sk = sprintf((char *)sp, "to %s\nfrom %s\n\n", to, from); if (bl) memcpy(sp + sk, body + 2, bl);
                uint8_t pk[32], sig[64]; int ok = !unhex(from, pk, 32) && !unhex(sg, sig, 64) && ed25519_verify(sig, sp, (uint64_t)sk + bl, pk); free(sp);
                printf("from @%.12s %s: %.*s", from, ok ? "(signature valid)" : "(SIGNATURE NOT VALID)", (int)bl, body ? body + 2 : ""); k++;
            }
            free(t);
        }
        if (!k) printf("no mail for @%.12s\n", me);
        return 0;
    }
    if (!strcmp(argv[1], "id")) { printf("%s\n", me); return 0; }
    return -1;
}
static const bc_text *texts(const store *S) { return S->x; }
int b_node_main(int argc, char **argv) {
    { int rc = release_main(argc, argv); if (rc >= 0) return rc; }
    if (argc >= 3 && !strcmp(argv[1], "meet")) return meet_main(argc, argv);
    if (argc >= 3 && (!strcmp(argv[1], "mail") || !strcmp(argv[1], "inbox") || !strcmp(argv[1], "id"))) { int rc = mail_main(argc, argv); if (rc >= 0) return rc; }
    static store S;
    if (argc >= 5 && !strcmp(argv[1], "store") && !strcmp(argv[2], "add")) {
        uint64_t n; uint8_t *s = slurp(argv[4], &n); if (!s) { perror(argv[4]); return 1; }
        printf("%016llx\n", (unsigned long long)add_source(argv[3], s, n)); return 0;
    }
    if (argc >= 6 && !strcmp(argv[1], "store") && (!strcmp(argv[2], "send") || !strcmp(argv[2], "receive"))) {
        /* b store send STORE message out.bm | b store receive STORE in.bm out: against every source, following held texts */
        if (store_load(&S, argv[3])) { perror(argv[3]); return 1; }
        if (!strcmp(argv[2], "send")) {
            uint64_t n, bits; uint8_t *m = slurp(argv[4], &n); if (!m) { perror(argv[4]); return 1; }
            bc_send(S.p, S.n, texts(&S), S.n, 1, m, n, argv[5], &bits);
            printf("%llu symbols -> %llu bits against state %016llx (%d sources)\n", (unsigned long long)n, (unsigned long long)bits, (unsigned long long)bc_state(S.p, S.n), S.n);
        } else {
            uint8_t *m; uint64_t n; int rc = bc_receive(S.p, S.n, texts(&S), S.n, 1, argv[4], &m, &n);
            if (rc) { fprintf(stderr, "refused (%d)\n", rc); return 3; }
            FILE *f = fopen(argv[5], "wb"); fwrite(m, 1, n, f); fclose(f); printf("%llu symbols received\n", (unsigned long long)n);
        }
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "store") && !strcmp(argv[2], "state")) {
        if (store_load(&S, argv[3])) { perror(argv[3]); return 1; }
        printf("state %016llx:", (unsigned long long)bc_state(S.p, S.n)); for (int i = 0; i < S.n; i++) printf(" %016llx", (unsigned long long)S.id[i]); printf("\n"); return 0;
    }
    if (argc >= 6 && !strcmp(argv[1], "node") && !strcmp(argv[2], "serve")) {
        if (store_load(&S, argv[4])) { perror(argv[4]); return 1; }
        int ls = socket(AF_INET, SOCK_STREAM, 0), one = 1; setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        struct sockaddr_in a = { 0 }; a.sin_family = AF_INET; a.sin_port = htons((uint16_t)atoi(argv[3])); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(ls, (struct sockaddr *)&a, sizeof a) || listen(ls, 1)) { perror("listen"); return 1; }
        printf("node %s serving on %s\n", argv[4], argv[3]); fflush(stdout);
        int fd = accept(ls, NULL, NULL); if (fd < 0) { perror("accept"); return 1; }
        if (sync_as(fd, &S, 0)) { fprintf(stderr, "sync failed\n"); return 1; }
        for (;;) {
            uint8_t op; if (rd(fd, &op, 1) || op == 'Q') break;
            uint64_t len; rd(fd, &len, 8); uint8_t *b = malloc(len); rd(fd, b, len);
            char tmp[1024]; snprintf(tmp, sizeof tmp, "%s/message.bm", argv[5]); FILE *f = fopen(tmp, "wb"); fwrite(b, 1, len, f); fclose(f); free(b);
            uint8_t *m; uint64_t n; int rc = bc_receive(S.p, S.n, texts(&S), S.n, 1, tmp, &m, &n); uint64_t st = 0;
            if (rc == 0) {
                char out[1024]; snprintf(out, sizeof out, "%s/received.txt", argv[5]); f = fopen(out, "wb"); fwrite(m, 1, n, f); fclose(f);
                add_source(S.dir, m, n); char dir[512]; snprintf(dir, sizeof dir, "%s", S.dir); store_load(&S, dir); st = bc_state(S.p, S.n);
                printf("  received %llu symbols from %llu bytes; added as a source; state now %016llx\n", (unsigned long long)n, (unsigned long long)len, (unsigned long long)st);
            } else printf("  refused a message (%d)\n", rc);
            wr(fd, &st, 8);
        }
        close(fd); close(ls); return 0;
    }
    if (argc >= 6 && !strcmp(argv[1], "node") && (!strcmp(argv[2], "sync") || !strcmp(argv[2], "send"))) {
        if (store_load(&S, argv[5])) { perror(argv[5]); return 1; }
        struct sockaddr_in a = { 0 }; a.sin_family = AF_INET; a.sin_port = htons((uint16_t)atoi(argv[4])); inet_pton(AF_INET, argv[3], &a.sin_addr);
        int fd = -1;
        for (int tries = 0;; tries++) {                            /* the peer may still be starting: try again, fresh */
            fd = socket(AF_INET, SOCK_STREAM, 0);
            if (!connect(fd, (struct sockaddr *)&a, sizeof a)) break;
            close(fd); if (tries > 100) { perror("connect"); return 1; }
            struct timespec w = { 0, 100000000L }; nanosleep(&w, NULL);
        }
        if (sync_as(fd, &S, 1)) { fprintf(stderr, "sync failed\n"); return 1; }
        if (!strcmp(argv[2], "send") && argc >= 7) {
            uint64_t n, bits, len; uint8_t *m = slurp(argv[6], &n); char tmp[1024]; snprintf(tmp, sizeof tmp, "%s/outgoing.bm", S.dir);
            bc_send(S.p, S.n, texts(&S), S.n, 1, m, n, tmp, &bits); uint8_t *b = slurp(tmp, &len); remove(tmp);
            uint8_t op = 'M'; wr(fd, &op, 1); wr(fd, &len, 8); wr(fd, b, len); sent_bytes += 9 + len;
            uint64_t theirs; rd(fd, &theirs, 8);
            add_source(S.dir, m, n); char dir[512]; snprintf(dir, sizeof dir, "%s", S.dir); store_load(&S, dir); uint64_t mine = bc_state(S.p, S.n);
            printf("  sent %llu symbols as %llu bytes (%.3f bits per symbol; %llu read while following a held text); their state %016llx, mine %016llx: %s\n",
                   (unsigned long long)n, (unsigned long long)len, 8.0 * (double)len / (double)n, (unsigned long long)bc_followed, (unsigned long long)theirs, (unsigned long long)mine,
                   theirs == mine ? "the same" : "DIFFERENT");
        }
        uint8_t q = 'Q'; wr(fd, &q, 1); close(fd);
        printf("  bytes this node put on the wire: %llu\n", (unsigned long long)sent_bytes); return 0;
    }
    fprintf(stderr, "b store add STORE text | store state STORE | node serve PORT STORE OUT | node sync HOST PORT STORE |\n  node send HOST PORT STORE message\n");
    return 2;
}
