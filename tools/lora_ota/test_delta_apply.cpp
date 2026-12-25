// Host test for delta_apply.h: progress, verification, failure, restart.
#include "delta_apply.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace labota;
using Bytes=std::vector<uint8_t>;

struct Target:DeltaTarget {
    Bytes base,patch,flash;Bytes image;int pages=0,failAt=-1;bool verified=false;
    bool readPatch(uint32_t o,uint8_t* out,size_t n) override {assert(o+n<=patch.size());memcpy(out,&patch[o],n);return true;}
    bool readBase(uint32_t o,uint8_t* out,size_t n) override {assert(o+n<=base.size());memcpy(out,&base[o],n);return true;}
    bool writePage(uint32_t o,const uint8_t* d,size_t n) override {
        assert(o+n<=flash.size());if(pages++==failAt)return false;memcpy(&flash[o],d,n);return true;
    }
    // Records are kept raw here: the container is checked with real deflate
    // in test_delta_decoder.
    size_t inflate(uint8_t* out,size_t c,const uint8_t* in,size_t n) override {if(n>c)return SIZE_MAX;memcpy(out,in,n);return n;}
    bool verify() override {verified=true;return flash==image;}
};
static void number(Bytes& b,uint32_t v) {
    uint8_t c=v&0x3f;v>>=6;
    while(v) {b.push_back(c|0x80);c=v&0x7f;v>>=7;}
    b.push_back(c);
}
static Target target() {
    Target t;
    for(int i=0;i<10000;++i)t.base.push_back(uint8_t(i*7));
    t.image=t.base;t.image[5000]+=3;t.image.push_back(9);
    t.flash.assign(t.image.size(),0xff);
    Bytes raw{0};number(raw,uint32_t(t.image.size()));number(raw,0);number(raw,uint32_t(t.base.size()));
    for(size_t i=0;i<t.base.size();++i)raw.push_back(i==5000?3:0);
    number(raw,1);raw.push_back(9);number(raw,0);
    for(size_t i=0;i<raw.size();i+=4096) {
        const size_t n=std::min<size_t>(4096,raw.size()-i);
        t.patch.push_back(uint8_t(n>>8));t.patch.push_back(uint8_t(n));t.patch.insert(t.patch.end(),raw.begin()+long(i),raw.begin()+long(i+n));
    }
    return t;
}
static void run(DeltaApply& a,Target& t) {
    uint32_t last=0;
    for(int n=0;a.state==DeltaApply::RUNNING;++n) {
        assert(n<100);const int before=t.pages;const bool changed=a.step();
        assert(t.pages-before<=1 && changed==(a.state!=DeltaApply::RUNNING));
        if(a.state==DeltaApply::RUNNING) {assert(a.progress()>=last);last=a.progress();}
    }
}
int main() {
    DeltaApply a;Target t=target();
    const auto start=[&] {return a.begin(t,uint32_t(t.patch.size()),uint32_t(t.base.size()),uint32_t(t.image.size()));};
    assert(!a.step() && a.progress()==0);
    assert(start());run(a,t);
    assert(a.state==DeltaApply::DONE && t.verified && t.flash==t.image && a.progress()==t.image.size() && !a.step());
    // The result differs from the signed image: never DONE.
    t.image[1]^=1;assert(start());run(a,t);assert(a.state==DeltaApply::FAILED && a.progress()==0);t.image[1]^=1;
    // Flash error: failed without verification, then a complete new attempt.
    t.pages=0;t.failAt=1;t.verified=false;assert(start());run(a,t);assert(a.state==DeltaApply::FAILED && !t.verified);
    t.pages=0;t.failAt=-1;assert(start());
    // Session lost in the middle, then applied again from the start.
    while(t.pages<2)assert(!a.step());
    a.stop();assert(a.state==DeltaApply::IDLE && !a.step());
    assert(start() && a.progress()==0);run(a,t);assert(a.state==DeltaApply::DONE && t.flash==t.image);
    assert(!a.begin(t,0,1,1) && a.state==DeltaApply::IDLE);
    std::puts("delta apply: all checks passed");
}
