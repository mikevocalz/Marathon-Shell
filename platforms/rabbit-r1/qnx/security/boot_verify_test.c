// SPDX-License-Identifier: MIT
#include "boot_verify.h"
#include <assert.h>
#ifdef NDEBUG
#error "Tests require assertions"
#endif
static EVP_PKEY *test_key(void) {
    EVP_PKEY *key = NULL;
    EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, NULL);
    assert(ctx && EVP_PKEY_keygen_init(ctx) == 1 && EVP_PKEY_keygen(ctx, &key) == 1);
    EVP_PKEY_CTX_free(ctx);
    return key;
}
int main(void) {
    unsigned char image[] = {1, 2, 3};
    const unsigned char prefix[] = "marathon/r1/qnx/boot/v1"
        "\x00\x00\x00\x02\x00\x00\x00\x00\x00\x00\x00\x09";
    unsigned char msg[sizeof(prefix) - 1 + 32], sig[64];
    memcpy(msg, prefix, sizeof(prefix) - 1);
    assert(EVP_Digest(image, 3, msg + sizeof(prefix) - 1, NULL, EVP_sha256(), NULL) == 1);
    EVP_PKEY *key = test_key(), *other = test_key();
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    size_t n = sizeof(sig);
    assert(ctx && EVP_DigestSignInit(ctx, NULL, NULL, NULL, key) == 1);
    assert(EVP_DigestSign(ctx, sig, &n, msg, sizeof(msg)) == 1);
    assert(r1_verify_boot(image, 3, sig, n, key, 2, 9, 9));
    assert(!r1_verify_boot(image, 3, sig, n, other, 2, 9, 9));
    assert(!r1_verify_boot(image, 3, sig, n, key, 3, 9, 9));
    assert(!r1_verify_boot(image, 3, sig, n, key, 2, 10, 9));
    assert(!r1_verify_boot(image, 3, sig, n, key, 2, 9, 10));
    assert(!r1_verify_boot(image, 3, sig, n-1, key, 2, 9, 9));
    image[0]++;
    assert(!r1_verify_boot(image, 3, sig, n, key, 2, 9, 9));
    EVP_MD_CTX_free(ctx);
    EVP_PKEY_free(key);
    EVP_PKEY_free(other);
}
