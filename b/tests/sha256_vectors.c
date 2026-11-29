#include "sha256.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
int main(void) {
    const char *in[] = { "", "abc", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
        "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu" };
    const char *want[] = { "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
        "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1" };
    int ok = 1; char h[65];
    for (int i = 0; i < 4; i++) { sha256_hex((const unsigned char *)in[i], strlen(in[i]), h); int m = !strcmp(h, want[i]); ok &= m; printf("%s  %s\n", m ? "ok  " : "FAIL", h); }
    unsigned char *a = malloc(1000000); memset(a, 'a', 1000000); sha256_hex(a, 1000000, h);
    int m = !strcmp(h, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"); ok &= m; printf("%s  %s  (one million 'a')\n", m ? "ok  " : "FAIL", h);
    return !ok;
}
