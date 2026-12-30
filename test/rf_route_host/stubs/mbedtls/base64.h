#pragma once
#include <openssl/evp.h>
inline int mbedtls_base64_decode(uint8_t* out,size_t capacity,size_t* n,const uint8_t* in,size_t length) {
    uint8_t b[64];int c=EVP_DecodeBlock(b,in,int(length));if(c<0||capacity<32)return 1;
    memcpy(out,b,32);*n=size_t(c)-1;return 0; // one padding character
}
