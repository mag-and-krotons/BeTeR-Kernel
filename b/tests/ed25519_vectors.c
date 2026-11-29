#include "ed25519.h"
#include <stdio.h>
#include <string.h>
static void unhex(const char *h, uint8_t *o) { for (size_t i = 0; i < strlen(h) / 2; i++) sscanf(h + 2 * i, "%2hhx", &o[i]); }
static void hex(const uint8_t *d, int n, char *o) { for (int i = 0; i < n; i++) sprintf(o + 2 * i, "%02x", d[i]); }
int main(void) {
    const char *T[][4] = {   /* RFC 8032, 7.1: TEST 1, 2, 3: secret key, public key, message, signature */
        { "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
          "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b" },
        { "4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb", "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
          "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00" },
        { "c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7", "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
          "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a" } };
    int ok = 1;
    for (int t = 0; t < 3; t++) {
        uint8_t sk[32], pk[32], want_pk[32], m[8], sig[64], want_sig[64]; char h[129]; size_t mn = strlen(T[t][2]) / 2;
        unhex(T[t][0], sk); unhex(T[t][1], want_pk); unhex(T[t][2], m); unhex(T[t][3], want_sig);
        ed25519_public(pk, sk); int a = !memcmp(pk, want_pk, 32);
        ed25519_sign(sig, m, mn, sk, pk); int b = !memcmp(sig, want_sig, 64);
        int c = ed25519_verify(want_sig, m, mn, want_pk);
        uint8_t bad[64]; memcpy(bad, want_sig, 64); bad[5] ^= 1; int d = !ed25519_verify(bad, m, mn, want_pk);
        uint8_t m2[8]; memcpy(m2, m, 8); m2[0] ^= 1; int e = !ed25519_verify(want_sig, m2, mn ? mn : 1, want_pk);
        hex(sig, 64, h);
        printf("test %d: public key %s | signature %s | verifies %s | altered signature refused %s | altered message refused %s\n",
               t + 1, a ? "ok" : "FAIL", b ? "ok" : "FAIL", c ? "ok" : "FAIL", d ? "ok" : "FAIL", e ? "ok" : "FAIL");
        ok &= a & b & c & d & e;
    }
    return !ok;
}
