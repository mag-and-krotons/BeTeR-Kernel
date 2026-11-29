/*
 * Mediation. Two systems, each with its own whole (its own definitions), each stating its condition for what counts
 * as reading a symbol. The mediator stands at the half: every symbol of a message is read from its dot against both
 * wholes. What closes under both passes; what does not returns to the sender as remainder, marked by whose
 * definitions it failed.
 */
#ifndef BMED_H
#define BMED_H
#include "b.h"
typedef struct { int peak; int k; } b_cond;          /* peak = 0: the symbol is among what returns (k observers or more);
                                                        peak = 1: and it stands at the peak */
int  b_cond_parse(const char *s, b_cond *c);         /* "among:2", "peak:1" */
/* per symbol: bit 1 = closes under the sender's condition, bit 2 = under the receiver's; 3 passes */
void b_mediate(const b_whole *X, b_cond cx, const b_whole *Y, b_cond cy, const uint8_t *m, uint64_t n, uint8_t *verdict);
#endif
