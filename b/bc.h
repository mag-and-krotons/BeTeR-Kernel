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
int      bc_build(const uint8_t *s, uint64_t n, bc_counts *C);   /* circular, as the whole is */
int      bc_save(const bc_counts *C, const char *path);
int      bc_open(bc_counts *C, const char *path);
int      bc_merge(const bc_counts *A, const bc_counts *B, bc_counts *out);
uint64_t bc_hash(const bc_counts *C);
/* the growing state on top of a count file: what the message has added so far */
typedef struct bc_grow bc_grow;
bc_grow *bc_grow_new(void);
void     bc_grow_free(bc_grow *g);
uint64_t bc_grow_hash(const bc_counts *C, const bc_grow *g);     /* names the state after the message */
/* frequencies (summing to at most 2^20) for the symbol after s[0..t), reading the base and what has grown */
void     bc_freq(const bc_counts *C, const bc_grow *g, const uint8_t *s, uint64_t t, uint32_t F[256]);
void     bc_add(bc_grow *g, const uint8_t *s, uint64_t t);       /* the symbol s[t] has passed */
int      bc_send(const bc_counts *C, int grow, const uint8_t *msg, uint64_t n, const char *out, uint64_t *bits, uint64_t *after);
int      bc_receive(const bc_counts *C, int grow, const char *in, uint8_t **msg, uint64_t *n, uint64_t *after);
extern uint64_t bc_acts;
#endif
