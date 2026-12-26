// SPDX-License-Identifier: MIT
#ifndef R1_BOOT_VERIFY_H
#define R1_BOOT_VERIFY_H

#include <openssl/evp.h>
#include <stdint.h>
#include <string.h>

// Detached Ed25519 signature over "marathon/r1/qnx/boot/v1" (no NUL),
// trusted board revision (u32 BE), release counter (u64 BE), SHA-256(image).
// The trusted loader must supply its own pinned key, revision and protected
// floor. Execute only the exact bytes verified, held immutable through handoff.
static inline int r1_verify_boot(const void *image, size_t size, const unsigned char *signature,
                                 size_t sig_size, EVP_PKEY *key, uint32_t revision,
                                 uint64_t release, uint64_t floor) {
    static const unsigned char domain[] = "marathon/r1/qnx/boot/v1";
    unsigned char              record[sizeof(domain) - 1 + 12 + 32];
    unsigned int               digest_size = 0;
    if (!image || !size || !signature || sig_size != 64 || !key ||
        EVP_PKEY_base_id(key) != EVP_PKEY_ED25519 || !release || release < floor)
        return 0;
    memcpy(record, domain, sizeof(domain) - 1);
    unsigned char *p = record + sizeof(domain) - 1;
    for (int i = 3; i >= 0; --i)
        *p++ = (unsigned char)(revision >> (8 * i));
    for (int i = 7; i >= 0; --i)
        *p++ = (unsigned char)(release >> (8 * i));
    if (EVP_Digest(image, size, p, &digest_size, EVP_sha256(), NULL) != 1 || digest_size != 32)
        return 0;
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    if (!ctx)
        return 0;
    int ok = EVP_DigestVerifyInit(ctx, NULL, NULL, NULL, key) == 1 &&
        EVP_DigestVerify(ctx, signature, sig_size, record, sizeof(record)) == 1;
    EVP_MD_CTX_free(ctx);
    return ok;
}
#endif
