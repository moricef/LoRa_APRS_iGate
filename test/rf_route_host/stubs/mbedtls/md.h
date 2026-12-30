#pragma once
#include <openssl/hmac.h>
enum {MBEDTLS_MD_SHA256};
inline int mbedtls_md_info_from_type(int t) {return t;}
inline int mbedtls_md_hmac(int,const uint8_t* k,size_t kn,const uint8_t* m,size_t n,uint8_t* out) {
    unsigned length=32;return HMAC(EVP_sha256(),k,int(kn),m,n,out,&length)?0:1;
}
