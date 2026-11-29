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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <time.h>

#define MAXSRC 256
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
    closedir(d); return 0;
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
static const bc_text *texts(const store *S) { return S->x; }
int b_node_main(int argc, char **argv) {
    static store S;
    if (argc >= 5 && !strcmp(argv[1], "store") && !strcmp(argv[2], "add")) {
        uint64_t n; uint8_t *s = slurp(argv[4], &n); if (!s) { perror(argv[4]); return 1; }
        printf("%016llx\n", (unsigned long long)add_source(argv[3], s, n)); return 0;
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
