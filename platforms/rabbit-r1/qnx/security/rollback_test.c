// SPDX-License-Identifier: MIT
#include "rollback.h"
#include <assert.h>
#ifdef NDEBUG
#error "Tests require assertions"
#endif
static uint64_t floor_value = 4;
static int reads_ok = 1, writes, mode;
static int read_floor(void *ctx, uint64_t *out) {
    (void)ctx;
    *out = floor_value;
    return reads_ok;
}
static int advance(void *ctx, uint64_t old, uint64_t next) {
    (void)ctx;
    ++writes;
    if (old != floor_value || next <= old || mode == 1) return 0;
    if (mode != 2) floor_value = next;
    return 1;
}
int main(void) {
    struct r1_counter counter = {NULL, read_floor, advance};
    unsigned char image[] = {42}, sig[64];
    const unsigned char prefix[] = "marathon/r1/qnx/boot/v1"
        "\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00\x00\x05";
    unsigned char record[sizeof(prefix)-1+32];
    memcpy(record, prefix, sizeof(prefix)-1);
    assert(EVP_Digest(image, 1, record+sizeof(prefix)-1, NULL, EVP_sha256(), NULL) == 1);
    EVP_PKEY_CTX *gen = EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, NULL);
    EVP_PKEY *key = NULL;
    assert(gen && EVP_PKEY_keygen_init(gen) == 1 && EVP_PKEY_keygen(gen, &key) == 1);
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    size_t size = sizeof(sig);
    assert(ctx && EVP_DigestSignInit(ctx, NULL, NULL, NULL, key) == 1);
    assert(EVP_DigestSign(ctx, sig, &size, record, sizeof(record)) == 1);
    struct r1_candidate c = {image, 1, sig, size, 5};
#define CHECK(stage, ok) r1_check_release(&c, &counter, key, 1, stage, ok)
    reads_ok = 0;
    assert(!CHECK(R1_BOOT, 1));
    reads_ok = 1;
    assert(CHECK(R1_INSTALL, 0) && CHECK(R1_BOOT, 0));
    assert(!CHECK(R1_CONFIRM, 0));
    sig[0] ^= 1;
    assert(!CHECK(R1_CONFIRM, 1));
    sig[0] ^= 1;
    assert(writes == 0 && floor_value == 4);
    mode = 1;
    assert(!CHECK(R1_CONFIRM, 1));
    mode = 2;
    assert(!CHECK(R1_CONFIRM, 1));
    mode = 0;
    assert(CHECK(R1_CONFIRM, 1) && floor_value == 5);
    assert(!CHECK(R1_INSTALL, 1) && CHECK(R1_BOOT, 1));
    assert(CHECK(R1_CONFIRM, 1) && writes == 3);
    floor_value = 6;
    assert(!CHECK(R1_BOOT, 1) && !CHECK(R1_CONFIRM, 1));
    EVP_MD_CTX_free(ctx);
    EVP_PKEY_free(key);
    EVP_PKEY_CTX_free(gen);
}
