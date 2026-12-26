#pragma once
#include "window_session.h"

// One transmission received by several stations. Each station first opens its
// own authenticated session, receives its signed WINDOW_START, and joins with
// a signed GROUP_JOIN naming a random group. Data and parity frames then carry
// that group instead of a session nonce, and no station key. As for a serving
// station, the final SHA-256 check of the signed manifest decides whether
// those bytes can ever be activated.
//
// Parity: Cauchy Reed-Solomon over GF(256), across the blocks of one page. Any
// m parity rows restore any m missing blocks, so one row repairs a different
// loss in each station.
namespace labota {
constexpr uint8_t GROUP_JOIN=46, GROUP_DATA=47, GROUP_PARITY=48;
constexpr char GROUP_ADDRESS[9]="*GROUP\0\0";

struct Gf256 {
    uint8_t exp[510],log[256];
    Gf256() {
        unsigned x=1;log[0]=0;
        for(unsigned i=0;i<255;++i) {
            exp[i]=exp[i+255]=uint8_t(x);log[x]=uint8_t(i);
            x<<=1;if(x&0x100)x^=0x11d;
        }
    }
    uint8_t mul(uint8_t a,uint8_t b) const {return a&&b?exp[log[a]+log[b]]:0;}
    uint8_t inverse(uint8_t a) const {return exp[255-log[a]];}
    // to ^= factor * from
    void add(uint8_t* to,const uint8_t* from,uint8_t factor,size_t n) const {
        if(!factor)return;
        const unsigned l=log[factor];
        for(size_t i=0;i<n;++i)if(from[i])to[i]^=exp[l+log[from[i]]];
    }
    // Row r of the Cauchy matrix, data block j (below 128).
    uint8_t factor(unsigned r,unsigned j) const {return inverse(uint8_t(128+r)^uint8_t(j));}
};

struct GroupTransfer {
    static constexpr unsigned ROWS=32,HELD=8,MAX_CHUNK=WindowGeometry::MAX_CHUNK;
    Gf256 field;
    uint8_t id[8]{};
    bool active=false;
    uint32_t page=UINT32_MAX;
    unsigned held=0;
    uint8_t row[HELD]{};
    uint8_t parity[HELD][MAX_CHUNK]{};

    void clear() {active=false;memset(id,0,sizeof id);drop();}
    void drop() {page=UINT32_MAX;held=0;}
    bool join(const uint8_t* body,size_t n) {
        static const uint8_t zero[8]{};
        if(n!=8 || !memcmp(body,zero,8))return false;
        memcpy(id,body,8);active=true;drop();return true;
    }
    // f is a complete inner OTA frame; controller is the peer of the session.
    bool accepts(const uint8_t* f,size_t n,const uint8_t controller[8]) const {
        if(!active || n<51 || n>255 || memcmp(f,"\x3c\xff\x7e",3) || f[3]!=2)return false;
        if(f[4]!=GROUP_DATA && f[4]!=GROUP_PARITY)return false;
        return n==51+((size_t(f[17])<<8)|f[18]) && !memcmp(f+5,id,8) &&
            !memcmp(f+19,controller,8) && !memcmp(f+27,GROUP_ADDRESS,8);
    }
    Status data(WindowSession& s,uint32_t offset,const uint8_t* bytes,size_t n) {
        Status r=s.data(offset,bytes,n);
        return r==OK?rebuild(s):r;
    }
    // body: row number, then one parity block of a full block length.
    Status repair(WindowSession& s,uint32_t base,const uint8_t* body,size_t n) {
        if(s.state!=RECEIVING)return ORDER;
        if(n!=1u+s.geometry.chunk || body[0]>=ROWS || base%PAGE_BYTES || base>=s.manifest.size)return FORMAT;
        if(base<s.written)return OK;
        if(base!=s.written)return ORDER;
        if(page!=base) {page=base;held=0;}
        for(unsigned i=0;i<held;++i)if(row[i]==body[0])return OK;
        if(held<HELD) {row[held]=body[0];memcpy(parity[held++],body+1,s.geometry.chunk);}
        return rebuild(s);
    }
private:
    Status rebuild(WindowSession& s) {
        if(!held || page!=s.written || s.state!=RECEIVING)return OK;
        const uint32_t bytes=s.pageSize(page);
        const unsigned chunk=s.geometry.chunk,count=s.geometry.count(bytes);
        unsigned lost[HELD],m=0;
        for(unsigned j=0;j<count;++j)if(!s.bits.test(j)) {
            if(m==held)return OK; // not enough rows yet
            lost[m++]=j;
        }
        if(!m)return OK;
        // Remove the received blocks from the first m rows, then solve. The rows
        // are consumed: the page is complete afterwards.
        uint8_t a[HELD][HELD];
        for(unsigned r=0;r<m;++r) {
            for(unsigned j=0;j<count;++j)if(s.bits.test(j)) {
                // The end of a short last block counts as 0xff, as in flash.
                field.add(parity[r],s.buffer+j*chunk,field.factor(row[r],j),std::min(chunk,unsigned(PAGE_BYTES-j*chunk)));
                for(unsigned k=PAGE_BYTES-j*chunk;k<chunk;++k)parity[r][k]^=field.mul(field.factor(row[r],j),0xff);
            }
            for(unsigned c=0;c<m;++c)a[r][c]=field.factor(row[r],lost[c]);
        }
        for(unsigned c=0;c<m;++c) {
            unsigned pivot=c;while(pivot<m && !a[pivot][c])++pivot;
            if(pivot==m) {drop();return VERIFY;} // impossible with distinct rows
            if(pivot!=c)for(unsigned k=0;k<std::max(chunk,m);++k) {
                if(k<m)std::swap(a[pivot][k],a[c][k]);
                if(k<chunk)std::swap(parity[pivot][k],parity[c][k]);
            }
            const uint8_t scale=field.inverse(a[c][c]);
            for(unsigned k=0;k<m;++k)a[c][k]=field.mul(a[c][k],scale);
            for(unsigned k=0;k<chunk;++k)parity[c][k]=field.mul(parity[c][k],scale);
            for(unsigned r=0;r<m;++r)if(r!=c && a[r][c]) {
                const uint8_t f=a[r][c];
                field.add(a[r],a[c],f,m);field.add(parity[r],parity[c],f,chunk);
            }
        }
        held=0;
        const uint32_t base=page;
        for(unsigned c=0;c<m;++c) {
            const uint32_t at=lost[c]*chunk;
            Status r=s.data(base+at,parity[c],std::min(uint32_t(chunk),bytes-at));
            if(r!=OK)return r;
        }
        return OK;
    }
};
}
