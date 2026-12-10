#include "serve_source.h"
#include <cassert>
#include <cstdio>

static size_t frame(uint8_t* f,uint8_t op,const uint8_t nonce[8],const char* sender,size_t body) {
    memset(f,0,256);memcpy(f,"\x3c\xff\x7e\x02",4);f[4]=op;memcpy(f+5,nonce,8);
    f[17]=uint8_t(body>>8);f[18]=uint8_t(body);memcpy(f+19,sender,strlen(sender));
    return 51+body;
}

int main() {
    using namespace labota;
    const uint8_t nonce[8]={1,2,3,4,5,6,7,8},zero[8]{};
    uint8_t name[8]={'F','L','G','S','T','F',0,0},f[256];
    ServeSource s;
    size_t n=frame(f,WINDOW_DATA,nonce,"FLGSTF",128);
    assert(!s.accepts(f,n,nonce)); // nothing authorised yet

    // Authorisation body: one address, zero-padded, no spaces or embedded gaps.
    assert(!s.set(name,7));
    uint8_t empty[8]{};assert(!s.set(empty,8));
    uint8_t spaced[8]={'F','L','G',' ','T','F',0,0};assert(!s.set(spaced,8));
    uint8_t gap[8]={'F','L',0,'S','T','F',0,0};assert(!s.set(gap,8));
    assert(s.set(name,8));

    for(uint8_t op:{WINDOW_DATA,WINDOW_QUERY,WINDOW_FINISH,SERVED_RETURN_NORMAL}) {
        n=frame(f,op,nonce,"FLGSTF",op==WINDOW_DATA?128:0);assert(s.accepts(f,n,nonce));
    }
    // Every operation that changes rights or the boot partition keeps the key.
    for(uint8_t op:{uint8_t(1),uint8_t(5),uint8_t(6),uint8_t(7),uint8_t(10),uint8_t(11),
                    WINDOW_START,WINDOW_ACTIVATE,SERVE_SOURCE,uint8_t(32),uint8_t(33)}) {
        n=frame(f,op,nonce,"FLGSTF",0);assert(!s.accepts(f,n,nonce));
    }
    n=frame(f,WINDOW_DATA,nonce,"OATMAN",128);assert(!s.accepts(f,n,nonce));   // other sender
    n=frame(f,WINDOW_DATA,nonce,"FLGSTF-1",128);assert(!s.accepts(f,n,nonce)); // prefix only
    n=frame(f,WINDOW_DATA,nonce,"FLGSTF",128);
    uint8_t other[8]={8,7,6,5,4,3,2,1};assert(!s.accepts(f,n,other));         // other session
    assert(!s.accepts(f,n,zero));                                              // no session
    assert(!s.accepts(f,n-1,nonce));                                           // length mismatch
    f[3]=3;assert(!s.accepts(f,n,nonce));f[3]=2;
    f[2]=0x7d;assert(!s.accepts(f,n,nonce));f[2]=0x7e;                          // route envelope
    assert(s.accepts(f,n,nonce));
    s.clear();assert(!s.accepts(f,n,nonce));
    puts("serve source: authorisation, allowed operations, sender, session and framing passed");
    return 0;
}
