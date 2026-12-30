#include "depot_store.h"
#include <zlib.h>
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
static std::vector<uint8_t> container(const std::vector<uint8_t>& image) {
    std::vector<uint8_t> c;
    for(size_t i=0;i<image.size();i+=PAGE_BYTES) {
        size_t n=std::min<size_t>(PAGE_BYTES,image.size()-i);
        z_stream s{};assert(deflateInit2(&s,9,Z_DEFLATED,-15,9,Z_DEFAULT_STRATEGY)==Z_OK);
        std::vector<uint8_t> out(deflateBound(&s,n));
        s.next_in=const_cast<uint8_t*>(image.data()+i);s.avail_in=unsigned(n);s.next_out=out.data();s.avail_out=unsigned(out.size());
        assert(deflate(&s,Z_FINISH)==Z_STREAM_END);size_t length=out.size()-s.avail_out;deflateEnd(&s);
        c.push_back(uint8_t(length>>8));c.push_back(uint8_t(length));c.insert(c.end(),out.begin(),out.begin()+length);
    }
    return c;
}
struct MemoryDepot : DepotIo {
    size_t inflate(uint8_t* out,size_t capacity,const uint8_t* in,size_t n) override {
        z_stream s{};if(inflateInit2(&s,-15)!=Z_OK)return SIZE_MAX;
        s.next_in=const_cast<uint8_t*>(in);s.avail_in=unsigned(n);s.next_out=out;s.avail_out=unsigned(capacity);
        int r=::inflate(&s,Z_FINISH);size_t produced=capacity-s.avail_out;bool all=s.avail_in==0;inflateEnd(&s);
        return r==Z_STREAM_END && all?produced:SIZE_MAX;
    }
    bool hashDecoded(DepotImage& image,uint8_t* sha) override {
        std::vector<uint8_t> all;
        for(uint32_t at=0;at<image.bytes();at+=PAGE_BYTES) {
            const uint8_t* p=image.page(at);if(!p)return false;
            all.insert(all.end(),p,p+image.pageBytes(at));
        }
        digest(all.data(),all.size(),sha);return true;
    }
    uint32_t limit=DEPOT_SLOT_BYTES;
    uint32_t slotBytes() const override {return limit;}
    uint32_t patchRoom=0;
    uint32_t patchBytes(unsigned s) const override {return limit?limit:s==0?patchRoom:0;}
    uint32_t applicationBytes() const override {return 0x1d0000;}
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
    bool saveIndex(const DepotIndex& i) override {
        index.assign(DepotIndex::EXTENDED_BYTES,0);i.encodeExtended(index.data());
        if(!i.hasStream())index.resize(DepotIndex::BYTES);
        return true;
    }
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

    // Compressed image: kept as its container, checked once decoded, served
    // either way. The other slot keeps a plain image.
    {
        std::vector<uint8_t> image(5*PAGE_BYTES+500); // half of it does not compress
        uint32_t noise=12345;for(size_t i=0;i<image.size();i++) {noise=noise*1103515245u+12345u;image[i]=i&1?uint8_t(noise>>24):uint8_t(i/300);}
        const auto packed=container(image);
        assert(packed.size()>2*PAGE_BYTES && packed.size()<image.size());
        uint8_t coded[47]{};manifest(coded,image,QRP);put32(coded,packed.size());coded[41]=128;coded[42]=1;put32(coded+43,image.size());
        MemoryDepot z;WindowDepotStore zs(z);DepotIndex list;
        {WindowSession plain(zs,true);manifest(m2,other,HELTEC);assert(plain.start(m2,40)==OK);send(plain,other);assert(plain.finish()==OK);}
        assert(z.index.size()==DepotIndex::BYTES && zs.select(1));
        {WindowSession half(zs,true);assert(half.start(coded,47)==OK);
         for(uint32_t o=0;o<PAGE_BYTES;o+=WINDOW_CHUNK)assert(half.data(o,packed.data()+o,WINDOW_CHUNK)==OK);}
        {WindowSession x(zs,true);uint8_t p[40];manifest(p,image,QRP);assert(x.start(p,40)==BUSY);}
        WindowSession x(zs,true);assert(x.start(coded,47)==OK && x.written==PAGE_BYTES);
        send(x,packed,PAGE_BYTES);assert(x.finish()==OK && x.activate()==STORAGE);
        assert(z.index.size()==DepotIndex::EXTENDED_BYTES && z.loadIndex(list));
        assert(list.find(coded+4,image.size())==1 && list.findStream(coded+4,packed.size())==1);
        assert(list.find(coded+4,packed.size())==-1 && list.findStream(coded+4,image.size())==-1);
        assert(list.find(m2+4,other.size())==0 && !list.slots[0].stream);
        assert(!memcmp(z.flash[1].data(),packed.data(),packed.size()));
        // Decoded view: forwards, back to a page being repaired, last short page.
        DepotImage view(z,1,packed.size(),image.size());
        std::vector<uint8_t> back(image.size());
        for(uint32_t o=0;o<image.size();o+=WINDOW_CHUNK)assert(view.read(o,back.data()+o,std::min<uint32_t>(WINDOW_CHUNK,image.size()-o)));
        assert(back==image && view.ended());
        uint8_t block[WINDOW_CHUNK];
        assert(view.read(PAGE_BYTES+256,block,sizeof block) && !memcmp(block,image.data()+PAGE_BYTES+256,sizeof block));
        assert(!view.read(image.size(),block,1) && !view.read(image.size()-10,block,11) && !view.read(PAGE_BYTES-10,block,20));
        // Rewriting the slot with a plain image drops the container size.
        assert(zs.discard());{WindowSession p(zs,true);manifest(m2,other,HELTEC);assert(p.start(m2,40)==OK);
            assert(z.loadIndex(list) && list.findStream(coded+4,packed.size())==-1);}

        // Damaged, truncated or trailing data never enters the index.
        for(int fault=0;fault<4;fault++) {
            auto wrongPack=packed;
            if(fault==0)wrongPack[40]^=0x10;
            if(fault==1)wrongPack.pop_back();
            if(fault==2) {wrongPack.push_back(0);wrongPack.push_back(0);}
            if(fault==3) {auto changed=image;changed[5000]^=1;wrongPack=container(changed);}
            uint8_t head[47];memcpy(head,coded,47);put32(head,wrongPack.size());
            MemoryDepot f;WindowDepotStore fs(f);WindowSession y(fs,true);
            assert(y.start(head,47)==OK);send(y,wrongPack);assert(y.finish()==VERIFY);
            assert(f.loadIndex(list) && list.find(coded+4,image.size())==-1 && list.findStream(coded+4,wrongPack.size())==-1);
        }
        uint8_t wide[47];memcpy(wide,coded,47);put32(wide+43,DEPOT_SLOT_BYTES+1);
        WindowSession w(badStore,true);assert(w.start(wide,47)==FORMAT);
        // A 4 MB board has room for patches only.
        MemoryDepot tiny;tiny.limit=0;tiny.patchRoom=0x38000;WindowDepotStore ts(tiny);WindowSession t(ts,true);
        assert(t.start(coded,47)==FORMAT);
    }
    WindowSession c(badStore,true);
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

    // Patches: this board only, never indexed, resumed from their own checkpoint.
    auto patchManifest=[&](const std::vector<uint8_t>& patch,uint32_t result) {
        std::vector<uint8_t> p(47);manifest(p.data(),patch,BOARD);
        memset(p.data()+4,0x77,32);p[41]=128;p[42]=WindowManifest::DELTA_PAGES;put32(p.data()+43,result);return p;
    };
    std::vector<uint8_t> patch;
    for(unsigned i=0;i<9;++i) {const uint16_t n=uint16_t(900+i*37);patch.push_back(n>>8);patch.push_back(uint8_t(n));patch.insert(patch.end(),n,uint8_t(i));}
    MemoryDepot area;WindowDepotStore patches(area);
    {WindowSession full(patches,true);manifest(m,image,QRP);assert(full.start(m,40)==OK);send(full,image);assert(full.finish()==OK);}
    assert(area.loadIndex(index) && index.slots[0].complete);
    auto pm=patchManifest(patch,1800000);
    {WindowSession busy(patches,true);assert(busy.start(pm.data(),47)==BUSY);} // explicit discard required
    assert(patches.discard());
    WindowSession half(patches,true);assert(half.start(pm.data(),47)==OK && half.manifest.decodedSize()==1800000);
    assert(area.loadIndex(index) && !index.slots[0].complete);
    for(uint32_t o=0;o<PAGE_BYTES;o+=WINDOW_CHUNK)assert(half.data(o,patch.data()+o,WINDOW_CHUNK)==OK);
    WindowSession rest(patches,true);assert(rest.start(pm.data(),47)==OK && rest.written==PAGE_BYTES);
    send(rest,patch,PAGE_BYTES);assert(rest.finish()==OK && rest.activate()==STORAGE);
    assert(area.loadIndex(index) && !index.slots[0].complete);
    WindowSession whole(patches,true);assert(whole.start(pm.data(),47)==OK && whole.written==patch.size() && whole.finish()==OK);
    {auto o=pm;put32(o.data()+36,BOARD==QRP?HELTEC:QRP);WindowSession x(patches,true);assert(x.start(o.data(),47)==FORMAT);}
    {auto o=pm;put32(o.data()+43,0x1d0001);WindowSession x(patches,true);assert(x.start(o.data(),47)==FORMAT);}
    {auto o=pm;put32(o.data()+43,0);WindowSession x(patches,true);assert(x.start(o.data(),47)==FORMAT);}
    {WindowSession x(none);assert(x.start(pm.data(),47)==FORMAT);} // never into the application slot
    // A container cut inside a record is refused at the end.
    {MemoryDepot b2;WindowDepotStore bs(b2);WindowSession x(bs,true);auto shorter=patch;shorter.pop_back();
     auto sm=patchManifest(shorter,1800000);assert(x.start(sm.data(),47)==OK);send(x,shorter);assert(x.finish()==VERIFY);}
    // 4 MB board: slot 0 is the patch partition, without any image depot.
    {MemoryDepot p2small;p2small.limit=0;p2small.patchRoom=0x38000;WindowDepotStore bs(p2small);
     WindowSession x(bs,true);assert(x.start(pm.data(),47)==OK);send(x,patch);assert(x.finish()==OK);
     WindowSession y(bs,true);manifest(m,image,BOARD);assert(y.start(m,40)==FORMAT);
     auto o=pm;put32(o.data(),0x38001);assert(y.start(o.data(),47)==FORMAT);
     assert(!bs.page(0x38000,patch.data(),1) && bs.page(0x37000,patch.data(),1));
     assert(bs.select(1));WindowSession z(bs,true);assert(z.start(pm.data(),47)==FORMAT);}

    puts("depot: patches, board acceptance, compressed images, store, index, resume, rewrite, SHA refusal and limits passed");
    return 0;
}
