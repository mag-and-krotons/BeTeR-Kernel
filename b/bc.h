/*
 * bc: how often each symbol followed each arriving view (0..5 symbols before it), and messages that carry only the
 * remainder against it. Integers only: the same reading on every machine. Merging two count files adds them.
 * As a message passes, sender and receiver both add every symbol to their state, so the two states advance in step.
 */
#ifndef BC_H
#define BC_H
#include <stdint.h>
#include <stddef.h>
#define BC_ORDERS 6                                             /* 0..5 symbols before */
typedef struct { uint64_t n, ns; uint64_t *k; uint32_t *off; uint8_t *s; uint32_t *c; } bc_table;
typedef struct { bc_table t[BC_ORDERS]; void *map; size_t maplen; } bc_counts;
int      bc_build(const uint8_t *s, uint64_t n, bc_counts *C);   /* a source: views look back only within it */
int      bc_save(const bc_counts *C, const char *path);
int      bc_open(bc_counts *C, const char *path);
int      bc_merge(const bc_counts *A, const bc_counts *B, bc_counts *out);
uint64_t bc_hash(const bc_counts *C);
/* the growing state on top of a count file: what the message has added so far */
typedef struct bc_grow bc_grow;
bc_grow *bc_grow_new(void);
void     bc_grow_free(bc_grow *g);
uint64_t bc_grow_hash(const bc_counts *C, const bc_grow *g);     /* names the state after the message */
/* a state is a set of sources; its name is the hash of their sorted names (each source named by bc_hash) */
uint64_t bc_state(const bc_counts *const *C, int nc);
/* frequencies (summing to at most 2^20) for the symbol after s[0..t): every source summed, plus what has grown */
void     bc_freq(const bc_counts *const *C, int nc, const bc_grow *g, const uint8_t *s, uint64_t t, uint32_t F[256]);
void     bc_add(bc_grow *g, const uint8_t *s, uint64_t t);       /* the symbol s[t] has passed */
/* a source's own text, indexed by every closure of 12 symbols in it: where the reading can follow a text it holds */
typedef struct { const uint8_t *s; uint64_t n; uint64_t *h, *p; uint64_t m; } bc_text;
int      bc_text_index(bc_text *T, const uint8_t *s, uint64_t n);
void     bc_text_free(bc_text *T);
int      bc_send(const bc_counts *const *C, int nc, const bc_text *X, int nx, int grow, const uint8_t *msg, uint64_t n, const char *out, uint64_t *bits);
int      bc_receive(const bc_counts *const *C, int nc, const bc_text *X, int nx, int grow, const char *in, uint8_t **msg, uint64_t *n);
extern uint64_t bc_followed;                                     /* symbols read while following a held text */
extern uint64_t bc_acts;
#endif
