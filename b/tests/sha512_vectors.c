#include "sha512.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static void hex(const uint8_t *d, char *o) { for (int i = 0; i < 64; i++) sprintf(o + 2 * i, "%02x", d[i]); }
int main(void) {
    const char *in[] = { "", "abc", "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu" };
    const char *want[] = {
        "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e",
        "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f",
        "8e959b75dae313da8cf4f72814fc143f8f7779c6eb9f7fa17299aeadb6889018501d289e4900f7e4331b99dec4b5433ac7d329eeb6dd26545e96e55b874be909" };
    int ok = 1; uint8_t d[64]; char h[129];
    for (int i = 0; i < 3; i++) { sha512((const uint8_t *)in[i], strlen(in[i]), d); hex(d, h); int m = !strcmp(h, want[i]); ok &= m; printf("%s %.32s...\n", m ? "ok  " : "FAIL", h); }
    uint8_t *a = malloc(1000000); memset(a, 'a', 1000000); sha512(a, 1000000, d); hex(d, h);
    int m = !strcmp(h, "e718483d0ce769644e2e42c7bc15b4638e1f98b13b2044285632a803afa973ebde0ff244877ea60a4cb0432ce577c31beb009c5c2c49aa2e4eadb217ad8cc09b");
    ok &= m; printf("%s %.32s...  (one million 'a')\n", m ? "ok  " : "FAIL", h);
    return !ok;
}
