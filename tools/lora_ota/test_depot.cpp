#include "depot_store.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace labota;

// Memory depot. The digest is a stand-in for SHA-256: any function of the
// bytes works, since manifests in this test are built with the same one.
static void digest(const uint8_t* p,uint32_t n,uint8_t out[32]) {
    uint32_t h=2166136261u;
    for(uint32_t i=0;i<n;i++)h=(h^p[i])*16777619u;
    for(int i=0;i<32;i++) {h=h*1103515245u+12345u;out[i]=uint8_t(h>>24);}
}
struct MemoryDepot : DepotIo {
    uint32_t limit=DEPOT_SLOT_BYTES;
    uint32_t slotBytes() const override {return limit;}
    std::vector<uint8_t> flash[DEPOT_SLOTS];
    std::vector<uint8_t> checkpoints[DEPOT_SLOTS];
    std::vector<uint8_t> index;
    MemoryDepot() {for(auto& f:flash)f.assign(DEPOT_SLOT_BYTES,0xff);}
    bool erase(unsigned s,uint32_t o,size_t n) override {if(o+n>DEPOT_SLOT_BYTES)return false;memset(flash[s].data()+o,0xff,n);return true;}
    bool write(unsigned s,uint32_t o,const uint8_t* d,size_t n) override {if(o+n>DEPOT_SLOT_BYTES)return false;memcpy(flash[s].data()+o,d,n);return true;}
    bool read(unsigned s,uint32_t o,uint8_t* out,size_t n) override {if(o+n>DEPOT_SLOT_BYTES)return false;memcpy(out,flash[s].data()+o,n);return true;}
    bool hash(unsigned s,uint32_t size,uint8_t sha[32]) override {if(size>DEPOT_SLOT_BYTES)return false;digest(flash[s].data(),size,sha);return true;}
    bool loadCheckpoint(unsigned s,uint8_t* r,size_t n) override {if(checkpoints[s].size()!=n)return false;memcpy(r,checkpoints[s].data(),n);return true;}
    bool saveCheckpoint(unsigned s,const uint8_t* r,size_t n) override {checkpoints[s].assign(r,r+n);return true;}
    bool clearCheckpoint(unsigned s) override {checkpoints[s].clear();return true;}
    bool loadIndex(DepotIndex& i) override {return !index.empty() && i.decode(index.data(),index.size());}
    bool saveIndex(const DepotIndex& i) override {index.assign(DepotIndex::BYTES,0);i.encode(index.data());return true;}
};

static void manifest(uint8_t m[40],const std::vector<uint8_t>& image,uint32_t board) {
    memset(m,0,40);put32(m,image.size());digest(image.data(),image.size(),m+4);put32(m+36,board);
}
static void send(WindowSession& s,const std::vector<uint8_t>& image,uint32_t from=0) {
    for(uint32_t o=from;o<image.size();o+=WINDOW_CHUNK)
        assert(s.data(o,image.data()+o,std::min<uint32_t>(WINDOW_CHUNK,image.size()-o))==OK);
}

int main() {
    constexpr uint32_t QRP=0x51524C50,HELTEC=0x484C5633,TTGO=0x54474732;
    std::vector<uint8_t> image(3*PAGE_BYTES+500);for(size_t i=0;i<image.size();i++)image[i]=uint8_t(i*7+i/97);
    uint8_t m[40];

    // The application session refuses another board; the depot accepts any known board.
    MemoryDepot io;WindowDepotStore store(io);WindowSession depot(store,true);
    struct NoStore : WindowStore {
        uint32_t capacity() const override {return 1u<<21;}
        bool load(WindowManifest&,uint32_t&) override {return false;}
        bool checkpoint(const WindowManifest&,uint32_t) override {return true;}
        bool page(uint32_t,const uint8_t*,size_t) override {return true;}
        bool same(uint32_t,const uint8_t*,size_t) override {return true;}
        bool finish(const WindowManifest&) override {return true;}
        bool activate(const WindowManifest&) override {return true;}
        bool discard() override {return true;}
    } none;
    WindowSession app(none);
    manifest(m,image,QRP);
    assert(app.start(m,40)==FORMAT);
    put32(m+36,0x12345678);assert(depot.start(m,40)==FORMAT);
    manifest(m,image,QRP);

    // Slot 1: store a QRP Labs image, then find it in the index.
    assert(store.select(1) && !store.select(2));
    assert(depot.start(m,40)==OK && depot.manifest.board==QRP);
    send(depot,image);
    assert(depot.written==image.size() && depot.finish()==OK && depot.state==READY);
    assert(depot.activate()==STORAGE); // never installed here
    DepotIndex index;assert(io.loadIndex(index));
    assert(index.find(m+4,image.size())==1 && index.slots[1].board==QRP && index.find(m+4,image.size()-1)==-1);

    // Resume after a restart: the checkpoint brings back manifest, board and position.
    std::vector<uint8_t> other(2*PAGE_BYTES+10,0x5a);
    uint8_t m2[40];manifest(m2,other,HELTEC);
    assert(store.select(0));WindowSession first(store,true);
    assert(first.start(m2,40)==OK);
    for(uint32_t o=0;o<PAGE_BYTES;o+=WINDOW_CHUNK)assert(first.data(o,other.data()+o,WINDOW_CHUNK)==OK);
    assert(first.written==PAGE_BYTES);
    WindowSession resumed(store,true);
    assert(resumed.start(m2,40)==OK && resumed.written==PAGE_BYTES && resumed.manifest.board==HELTEC);
    send(resumed,other,PAGE_BYTES);
    assert(resumed.finish()==OK);
    assert(io.loadIndex(index) && index.find(m2+4,other.size())==0 && index.find(m+4,image.size())==1);

    // Rewriting a slot withdraws it from the index until it is complete again.
    WindowSession again(store,true);
    assert(store.discard() && again.start(m,40)==OK);
    assert(io.loadIndex(index) && index.find(m2+4,other.size())==-1);

    // A corrupted slot fails the final check and stays out of the index.
    MemoryDepot bad;WindowDepotStore badStore(bad);WindowSession b(badStore,true);
    manifest(m,image,TTGO);assert(b.start(m,40)==OK);
    std::vector<uint8_t> wrong=image;wrong[100]^=1;send(b,wrong);
    assert(b.finish()==VERIFY);
    assert(!bad.loadIndex(index) || index.find(m+4,image.size())==-1);

    // Compressed containers and oversized images are refused by the depot.
    uint8_t coded[47]{};memcpy(coded,m,40);coded[40]=0;coded[41]=128;coded[42]=1;put32(coded+43,1000);
    WindowSession c(badStore,true);assert(c.start(coded,47)==FORMAT);
    uint8_t big[40];memcpy(big,m,40);put32(big,DEPOT_SLOT_BYTES+1);assert(c.start(big,40)==FORMAT);
    // A P2 depot ends before the two reserved patch areas.
    MemoryDepot smaller;WindowDepotStore p2(smaller);
    WindowManifest saved{};saved.board=QRP;saved.size=0x1e0001;
    assert(p2.checkpoint(saved,0)); // valid under the old layout
    smaller.limit=0x1e0000;
    uint32_t done=0;
    assert(!p2.load(saved,done) && !p2.checkpoint(saved,0));
    WindowSession limited(p2,true);put32(big,smaller.limit+1);
    assert(limited.start(big,40)==FORMAT);
    put32(big,smaller.limit);
    assert(limited.start(big,40)==OK);
    const uint8_t byte=0xa5;
    assert(p2.page(smaller.limit-PAGE_BYTES,&byte,1));
    assert(!p2.page(smaller.limit,&byte,1) && smaller.flash[0][smaller.limit]==0xff);
    smaller.limit=0;
    assert(!p2.page(0,&byte,1));

    puts("depot: board acceptance, store, index, resume, rewrite, SHA refusal and limits passed");
    return 0;
}
