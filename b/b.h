/*
 * b: the BeTeR kernel on raw symbols. C99, no dependencies.
 * A stream of symbols (any bytes) closes on itself. Every symbol is read from its own dot by 24 observers, each seeing
 * a symbols before it and b after it (a, b <= 4, not both 0); their readings against the whole are superposed.
 * The whole: for every observer, every view it has seen, and the set of symbols that stood at that dot.
 * Merging is a union (exact, any order); a diff is what one whole holds that another lacks; a hash names a state.
 * Each whole also records the order in which it first met its symbols: its own construction, kept as provenance.
 */
#ifndef B_H
#define B_H
#include <stdint.h>
#include <stddef.h>
#define B_SHAPES 24
typedef struct { uint64_t k; uint64_t m[4]; } b_rec;          /* a view, and the symbols met at its dot */
typedef struct {
    uint64_t n[B_SHAPES]; b_rec *r[B_SHAPES];
    uint16_t nmet; uint8_t first[256];                          /* symbols in the order first met */
    void *map; size_t maplen;
} b_whole;
void     b_shape(int o, int *a, int *b);
uint64_t b_key(const uint8_t *s, uint64_t n, uint64_t t, int a, int b);   /* the view, circular */
int      b_build(const uint8_t *s, uint64_t n, b_whole *W);
int      b_save(const b_whole *W, const char *path);
int      b_open(b_whole *W, const char *path);
int      b_merge(const b_whole *A, const b_whole *B, b_whole *out);        /* union: exact, any order */
int      b_diff(const b_whole *A, const b_whole *B, b_whole *out);         /* what A holds that B lacks */
uint64_t b_hash(const b_whole *W);                                         /* names the content, not its history */
uint64_t b_size(const b_whole *W);                                         /* bytes on disk */
void     b_free(b_whole *W);
void     b_read(const b_whole *W, const uint8_t *s, uint64_t n, uint64_t t, uint8_t sig[256]);
extern uint64_t b_acts, b_closures;
#endif
