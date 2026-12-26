#include "group_transfer.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>
using namespace labota;
struct Memory : WindowStore {
    std::vector<uint8_t> flash=std::vector<uint8_t>(1<<16,0xff);
    WindowManifest m;uint32_t committed=0;bool saved=false,fail=false;
    uint32_t capacity() const override {return flash.size();}
    bool load(WindowManifest& o,uint32_t& c) override {if(saved) {o=m;c=committed;}return saved;}
    bool checkpoint(const WindowManifest& w,uint32_t c) override {m=w;committed=c;return saved=true;}
    bool page(uint32_t o,const uint8_t* d,size_t n) override {if(fail)return false;memcpy(&flash[o],d,n);return true;}
    bool same(uint32_t o,const uint8_t* d,size_t n) override {return !memcmp(&flash[o],d,n);}
    bool finish(const WindowManifest&) override {return true;}
    bool activate(const WindowManifest&) override {return true;}
    bool discard() override {saved=false;return true;}
};
static const Gf256 gf;
static std::vector<uint8_t> parityOf(const std::vector<uint8_t>& image,uint32_t base,unsigned chunk,unsigned row) {
    std::vector<uint8_t> out(1+chunk);out[0]=row;
    const uint32_t bytes=std::min<uint32_t>(PAGE_BYTES,image.size()-base);
    for(unsigned j=0;j*chunk<bytes;++j)for(unsigned k=0;k<chunk;++k) {
        const uint32_t at=j*chunk+k;
        out[1+k]^=gf.mul(gf.factor(row,j),at<bytes?image[base+at]:0xff);
    }
    return out;
}
static void start(WindowSession& s,uint32_t size,unsigned chunk) {
    uint8_t m[42]{};put32(m,size);put32(m+36,BOARD);m[40]=chunk>>8;m[41]=chunk;
    assert(s.start(m,42)==OK);
}
int main() {
    std::mt19937 rng(7);
    for(unsigned a=1;a<256;++a)assert(gf.mul(a,gf.inverse(a))==1);
    // Every loss pattern size, block length and a short last page.
    for(unsigned chunk:{32u,128u,204u})for(uint32_t size:{4096u,4097u,9000u,8192u+130u})for(unsigned loss=0;loss<=9;++loss)for(int turn=0;turn<6;++turn) {
        std::vector<uint8_t> image(size);for(auto& b:image)b=rng();
        Memory store;WindowSession s(store);GroupTransfer g;start(s,size,chunk);
        const uint8_t id[8]={1};assert(g.join(id,8));
        for(uint32_t base=0;base<size;base+=PAGE_BYTES) {
            const uint32_t bytes=std::min(PAGE_BYTES,size-base);
            const unsigned count=s.geometry.count(bytes);
            std::vector<unsigned> order(count);for(unsigned i=0;i<count;++i)order[i]=i;
            std::shuffle(order.begin(),order.end(),rng);
            const unsigned lost=std::min(loss,count);
            std::vector<unsigned> rows(GroupTransfer::ROWS);for(unsigned i=0;i<rows.size();++i)rows[i]=i;
            std::shuffle(rows.begin(),rows.end(),rng);
            unsigned sentRows=0;
            // One row may arrive before the data.
            if(turn%2) {auto p=parityOf(image,base,chunk,rows[sentRows++]);assert(g.repair(s,base,p.data(),p.size())==OK);}
            for(unsigned i=lost;i<count;++i)
                assert(g.data(s,base+order[i]*chunk,&image[base+order[i]*chunk],std::min(chunk,unsigned(bytes-order[i]*chunk)))==OK);
            while(sentRows<lost && sentRows<GroupTransfer::HELD) {
                assert(s.written==base);
                auto p=parityOf(image,base,chunk,rows[sentRows]);
                assert(g.repair(s,base,p.data(),p.size())==OK);
                if(++sentRows<lost)assert(g.repair(s,base,p.data(),p.size())==OK); // a repeated row adds nothing
            }
            if(lost>GroupTransfer::HELD) { // more losses than rows held: one block again, then solved
                assert(s.written==base);
                assert(g.data(s,base+order[0]*chunk,&image[base+order[0]*chunk],std::min(chunk,unsigned(bytes-order[0]*chunk)))==OK);
            }
            assert(s.written==base+bytes);
            auto late=parityOf(image,base,chunk,31);assert(g.repair(s,base,late.data(),late.size())==(s.written==size||base<s.written?OK:ORDER));
        }
        assert(!memcmp(store.flash.data(),image.data(),size) && s.finish()==OK);
    }
    { // refusals
        std::vector<uint8_t> image(9000,5);Memory store;WindowSession s(store);GroupTransfer g;
        auto p=parityOf(image,0,128,0);assert(g.repair(s,0,p.data(),p.size())==ORDER);
        start(s,9000,128);
        uint8_t zero[8]{};assert(!g.join(zero,8) && !g.join((const uint8_t*)"1234567",7));
        assert(g.repair(s,1,p.data(),p.size())==FORMAT && g.repair(s,0,p.data(),p.size()-1)==FORMAT && g.repair(s,12288,p.data(),p.size())==FORMAT);
        assert(g.repair(s,4096,p.data(),p.size())==ORDER);
        p[0]=32;assert(g.repair(s,0,p.data(),p.size())==FORMAT);
        // A page that cannot be written is received again, never skipped.
        store.fail=true;for(unsigned i=1;i<32;++i)assert(g.data(s,i*128,&image[i*128],128)==OK);
        p[0]=0;assert(g.repair(s,0,p.data(),p.size())==STORAGE && s.written==0 && !s.bits);
        store.fail=false;for(unsigned i=0;i<32;++i)assert(g.data(s,i*128,&image[i*128],128)==OK);
        assert(s.written==4096);
    }
    { // frames
        GroupTransfer g;const uint8_t id[8]={9,9},me[8]={'C','T','R','L'};
        std::vector<uint8_t> f(51+128);memcpy(f.data(),"\x3c\xff\x7e\x02",4);f[4]=GROUP_DATA;memcpy(&f[5],id,8);f[18]=128;
        memcpy(&f[19],me,8);memcpy(&f[27],GROUP_ADDRESS,8);
        assert(!g.accepts(f.data(),f.size(),me));
        assert(g.join(id,8) && g.accepts(f.data(),f.size(),me) && !g.accepts(f.data(),f.size()-1,me));
        for(unsigned at:{0u,3u,4u,5u,19u,27u}) {auto x=f;x[at]^=0x40;assert(!g.accepts(x.data(),x.size(),me));}
        f[4]=WINDOW_ACTIVATE;assert(!g.accepts(f.data(),f.size(),me));
        g.clear();f[4]=GROUP_DATA;assert(!g.accepts(f.data(),f.size(),me));
    }
    { // same row as TestGroupParityVector in Graywolf
        std::vector<uint8_t> page(3970);for(unsigned i=0;i<page.size();++i)page[i]=uint8_t(i*7+(i>>8));
        char text[35];auto row=parityOf(page,0,128,5);for(int i=0;i<17;++i)snprintf(text+2*i,3,"%02x",row[i]);
        assert(!strcmp(text,"0574478b5c6e0e2081556cf35921a85f80"));
    }
    puts("group transfer ok");
}
