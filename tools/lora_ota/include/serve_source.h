#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "window_session.h"

// A station B serving its own image to this target. The controller names B
// in a signed SERVE_SOURCE command after the signed WINDOW_START; B then sends
// data frames without this target's key. The final SHA-256 check of the
// signed manifest decides whether those bytes can ever be activated.
namespace labota {
constexpr uint8_t SERVE_SOURCE=36;
constexpr uint8_t SERVED_RETURN_NORMAL=12; // RETURN_NORMAL in rf_ota.cpp

struct ServeSource {
    uint8_t source[8]{};
    bool active=false;

    void clear() {active=false;memset(source,0,sizeof source);}
    // body: the serving station's address, space-free and zero-padded to 8 bytes.
    bool set(const uint8_t* body,size_t size) {
        if(size!=8 || !body[0])return false;
        for(size_t i=0;i<8;i++) {
            if(!body[i]) {
                for(size_t j=i;j<8;j++)if(body[j])return false;
                break;
            }
            if(body[i]==' ')return false;
        }
        memcpy(source,body,8);active=true;return true;
    }
    static bool allowedOp(uint8_t op) {
        return op==WINDOW_DATA || op==WINDOW_QUERY || op==WINDOW_FINISH || op==SERVED_RETURN_NORMAL;
    }
    // f is a complete inner OTA frame; nonce is the current session nonce.
    bool accepts(const uint8_t* f,size_t n,const uint8_t nonce[8]) const {
        if(!active || n<51 || n>255 || memcmp(f,"\x3c\xff\x7e",3) || f[3]!=2)return false;
        size_t body=(size_t(f[17])<<8)|f[18];
        if(n!=51+body || !allowedOp(f[4]))return false;
        static const uint8_t zero[8]{};
        if(!memcmp(nonce,zero,8) || memcmp(f+5,nonce,8))return false;
        return !memcmp(f+19,source,8);
    }
};
}
