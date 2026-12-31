#pragma once
#include <openssl/evp.h>
#include <openssl/hmac.h>
struct mbedtls_md_info_t {};
enum { MBEDTLS_MD_SHA256 };
inline const mbedtls_md_info_t* mbedtls_md_info_from_type(int) { static mbedtls_md_info_t info; return &info; }
inline int mbedtls_md_hmac(const mbedtls_md_info_t*, const uint8_t* k, size_t kn, const uint8_t* m, size_t n, uint8_t* out) {
    unsigned length = 32;
    return HMAC(EVP_sha256(), k, int(kn), m, n, out, &length) ? 0 : 1;
}
inline int mbedtls_md(const mbedtls_md_info_t*, const uint8_t* m, size_t n, uint8_t* out) {
    unsigned length = 32;
    return EVP_Digest(m, n, out, &length, EVP_sha256(), nullptr) ? 0 : 1;
}
