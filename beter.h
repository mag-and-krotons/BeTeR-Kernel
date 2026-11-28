/*
 * beter: the reading kernel of the BeTeR structure. C99, no dependencies, integers only.
 *
 * band   positions (n mod 3, n mod 4); walking; taking away by adding the rest of the lap
 * walk   the 26 letters on the ladder; Z[zeta] with zeta^4 = zeta^2 - 1; twists; exact remainders,
 *        arriving and leaving (pi away)
 * whole  a book indexed by every observer's walk; one versioned file, read in place; adding text only adds,
 *        merging two wholes is a union, exact and independent of order
 * read   the act: every observer of a letter closes against the whole, their readings are superposed, and the
 *        letter is read where the superposed signal peaks
 */
#ifndef BETER_H
#define BETER_H
#include <stdint.h>
#include <stddef.h>

/* ---- band ---- */
typedef struct { int place; int quarter; } beter_pos;          /* (n mod 3, n mod 4) */
beter_pos beter_band_pos(uint64_t n);
beter_pos beter_band_add(beter_pos p, beter_pos q);
int       beter_band_n(beter_pos p);                              /* the one n in 0..11 with this pair */
beter_pos beter_band_take(beter_pos p, beter_pos q);              /* p with q taken away: adds the rest of q's lap */

/* ---- walk ---- */
#define BETER_MAXLEN 30
extern int8_t  BETER_LADDER2[26];                                  /* doubled ladder values, a..z */
extern int16_t BETER_TWIST[12][4];                                 /* zeta^d over 1, zeta, zeta^2, zeta^3 */
void beter_init(void);

/* ---- observers ---- */
#define BETER_SPAN 4
#define BETER_NOBS 25                                              /* 24 spans (a, b <= 4, not both 0) + the word */
#define BETER_NARR 6                                               /* arriving only: a = 0..4 letters before, + the prefix */
#define BETER_NTAB (BETER_NOBS + BETER_NARR)
#define BETER_END 26                                               /* the silence that ends a word */
typedef struct { int16_t v[8]; uint8_t s, e, pad[2]; } beter_key;  /* arriving and leaving remainders, edges */
void beter_obs_shape(int o, int *a, int *b);                       /* o = 24: the whole word (a = b = -1) */
/* the key with which observer o sees letter p of word w (length L); returns 0 if o cannot see it */
int  beter_obs_key(int o, const int8_t *w, int L, int p, beter_key *k);

/* the key with which arriving observer o (0..5) sees position p of a word, from the letters before it only */
int  beter_arr_key(int o, const int8_t *w, int p, beter_key *k);

/* ---- whole ---- */
typedef struct { beter_key k; uint32_t mask; } beter_rec;          /* the letters met where this walk returns */
typedef struct { beter_key k; uint32_t c[27]; } beter_crec;       /* how often each symbol followed this arriving walk */
typedef struct { uint64_t n[BETER_NTAB]; beter_rec *r[BETER_NOBS]; beter_crec *cr[BETER_NARR]; void *map; size_t maplen; } beter_whole;
/* words: letters 0..25, one word after another; lens: each word's length (0 = an unknown word, a silence) */
int  beter_whole_build(const int8_t *letters, const int *lens, size_t nwords, beter_whole *W);
int  beter_whole_save(const beter_whole *W, const char *path);
int  beter_whole_open(beter_whole *W, const char *path);           /* read in place (mmap) */
int  beter_whole_merge(const beter_whole *A, const beter_whole *B, beter_whole *out);
void beter_whole_free(beter_whole *W);
uint64_t beter_whole_hash(const beter_whole *W);                   /* one exact name for the state of a whole */

/* ---- read ---- */
/* superposed signal for letter p of word w: sig[c] = number of observers whose returns hold letter c */
void beter_read(const beter_whole *W, const int8_t *w, int L, int p, uint8_t sig[26]);
/* what follows the first p letters of a word (26 letters and the word's end), as integer frequencies summing to
   at most 65536: from the shortest arriving walk to the whole prefix, each walk keeping open, for symbols it never
   met, a share set by how many distinct symbols it has met (Witten-Bell). Integers only, the same on every machine. */
void beter_next_freq(const beter_whole *W, const int8_t *w, int p, uint32_t F[27]);
/* the kernel's own clock: acts (an observer closing against the whole) and closures (acts whose walk returns) */
extern uint64_t beter_acts, beter_closures;
#endif
