#include "serve_engine.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace labota;

// Target flash: checks nothing but stores pages, like the firmware's store
// before the final SHA-256 check (store.finish).
struct MemoryPages : WindowStore {
    std::vector<uint8_t> flash=std::vector<uint8_t>(65536,0xff);
    WindowManifest record;uint32_t committed=0;bool saved=false;
    const std::vector<uint8_t>* expected=nullptr;
    uint32_t capacity() const override {return flash.size();}
    bool load(WindowManifest& m,uint32_t& c) override {if(!saved)return false;m=record;c=committed;return true;}
    bool checkpoint(const WindowManifest& m,uint32_t c) override {record=m;committed=c;saved=true;return true;}
    bool page(uint32_t off,const uint8_t* p,size_t n) override {memcpy(flash.data()+off,p,n);return true;}
    bool same(uint32_t o,const uint8_t* p,size_t n) override {return !memcmp(flash.data()+o,p,n);}
    bool finish(const WindowManifest& m) override {return !memcmp(flash.data(),expected->data(),m.size);}
    bool activate(const WindowManifest&) override {return true;}
    bool discard() override {saved=false;return true;}
};

// The target side of rf_ota.cpp for served frames: ServeSource check, the
// window session, and reply() addressed to the sender.
struct Target {
    MemoryPages store;WindowSession pages{store};ServeSource source;
    uint8_t self[8]={'O','A','T','M','A','N',0,0},nonce[8]={9,8,7,6,5,4,3,2};
    std::vector<std::vector<uint8_t>> replies;
    unsigned received=0,dropEvery=0,rejected=0,returned=0;
    void receive(const uint8_t* f,size_t n) {
        ++received;
        if(!source.accepts(f,n,nonce) || memcmp(f+27,self,8)) {++rejected;return;}
        if(f[4]==WINDOW_DATA && dropEvery && received%dropEvery==0)return; // lost on air
        size_t body=(size_t(f[17])<<8)|f[18];uint32_t offset=get32(f+13);Status result=FORMAT;
        if(f[4]==WINDOW_DATA) {pages.data(offset,f+35,body);return;} // a burst has no reply
        if(f[4]==WINDOW_QUERY)result=body==4 && offset%PAGE_BYTES==0?OK:FORMAT;
        else if(f[4]==WINDOW_FINISH)result=body || offset!=pages.manifest.size?FORMAT:pages.finish();
        else if(f[4]==SERVED_RETURN_NORMAL) {result=OK;++returned;}
        std::vector<uint8_t> r(61,0);
        memcpy(r.data(),"\x3c\xff\x7e\x02",4);r[4]=128;memcpy(r.data()+5,nonce,8);memcpy(r.data()+13,f+13,4);
        memcpy(r.data()+19,self,8);memcpy(r.data()+27,f+19,8);r[35]=f[4];r[36]=result;put32(r.data()+37,pages.written);
        if(f[4]==WINDOW_QUERY)pages.bitmap(offset).encode(r.data()+41,4);
        else r.resize(57);
        replies.push_back(r);
    }
};

struct Station : ServeIo {
    const std::vector<uint8_t>& image;Target& target;unsigned sent=0;bool failRead=false;
    Station(const std::vector<uint8_t>& i,Target& t):image(i),target(t) {}
    bool read(uint32_t o,uint8_t* out,size_t n) override {
        if(failRead || o+n>image.size())return false;
        memcpy(out,image.data()+o,n);return true;
    }
    bool send(const uint8_t* f,size_t n) override {++sent;target.receive(f,n);return true;}
};

static void run(ServeEngine& engine,Station& io,Target& target,uint32_t& now,unsigned limit=100000) {
    for(unsigned i=0;i<limit && engine.active();i++) {
        engine.tick(now,io);
        for(auto& r:target.replies)engine.reply(r.data(),r.size());
        target.replies.clear();
        now+=10;
    }
}

int main() {
    constexpr uint32_t size=3*PAGE_BYTES+1000;
    std::vector<uint8_t> image(size);for(uint32_t i=0;i<size;i++)image[i]=uint8_t(i*13+i/251);
    uint8_t manifest[40]{};put32(manifest,size);manifest[4]=1;put32(manifest+36,BOARD);
    const uint8_t serving[8]={'F','L','G','S','T','F',0,0},other[8]={'W','H','T','A','N','K',0,0};

    // Complete transfer with one block in seven lost: repairs, finish, return.
    {
        Target t;t.store.expected=&image;assert(t.pages.start(manifest,40)==OK);
        assert(t.source.set(serving,8));t.dropEvery=7;
        Station io(image,t);ServeEngine e;uint32_t now=1000;
        assert(e.begin(serving,t.self,t.nonce,size,0,20000));
        run(e,io,t,now);
        assert(e.state==ServeEngine::DONE && e.failure==ServeEngine::NONE);
        assert(t.pages.state==READY && t.pages.written==size && e.repairs>0 && t.returned==1 && !t.rejected);
        assert(!memcmp(t.store.flash.data(),image.data(),size));
    }
    // Resume from the durable offset the target reported.
    {
        Target t;t.store.expected=&image;assert(t.pages.start(manifest,40)==OK);assert(t.source.set(serving,8));
        Station io(image,t);ServeEngine e;uint32_t now=0;
        for(uint32_t o=0;o<PAGE_BYTES;o+=WINDOW_CHUNK)assert(t.pages.data(o,image.data()+o,WINDOW_CHUNK)==OK);
        assert(t.pages.written==PAGE_BYTES);
        assert(!e.begin(serving,t.self,t.nonce,size,100,20000)); // not a page boundary
        assert(e.begin(serving,t.self,t.nonce,size,PAGE_BYTES,20000));
        run(e,io,t,now);
        assert(e.state==ServeEngine::DONE && t.pages.state==READY);
        assert(io.sent<4+(size-PAGE_BYTES)/WINDOW_CHUNK+8); // first page not resent
    }
    // A station the controller did not name is ignored; the engine gives up.
    {
        Target t;t.store.expected=&image;assert(t.pages.start(manifest,40)==OK);assert(t.source.set(other,8));
        Station io(image,t);ServeEngine e;uint32_t now=0;
        assert(e.begin(serving,t.self,t.nonce,size,0,2000));
        run(e,io,t,now);
        assert(e.state==ServeEngine::FAILED && e.failure==ServeEngine::NO_REPLY);
        assert(t.pages.written==0 && t.rejected==t.received);
    }
    // Wrong bytes from the server: pages commit, the SHA-256 check refuses them.
    {
        std::vector<uint8_t> wrong=image;wrong[5000]^=1;
        Target t;t.store.expected=&image;assert(t.pages.start(manifest,40)==OK);assert(t.source.set(serving,8));
        Station io(wrong,t);ServeEngine e;uint32_t now=0;
        assert(e.begin(serving,t.self,t.nonce,size,0,20000));
        run(e,io,t,now);
        assert(e.state==ServeEngine::FAILED && e.failure==ServeEngine::FINISH_REFUSED);
        assert(t.pages.state==RECEIVING && t.pages.finish()==VERIFY);
    }
    // Local read failure and explicit stop.
    {
        Target t;t.store.expected=&image;assert(t.pages.start(manifest,40)==OK);assert(t.source.set(serving,8));
        Station io(image,t);io.failRead=true;ServeEngine e;uint32_t now=0;
        assert(e.begin(serving,t.self,t.nonce,size,0,20000));
        e.tick(now,io);assert(e.state==ServeEngine::FAILED && e.failure==ServeEngine::READ);
        io.failRead=false;assert(e.begin(serving,t.self,t.nonce,size,0,20000));
        e.tick(now,io);e.stop();assert(e.state==ServeEngine::RETURNING && e.active());
        unsigned before=t.returned;run(e,io,t,now);
        assert(e.state==ServeEngine::FAILED && e.failure==ServeEngine::STOPPED && t.returned==before+1);
        assert(t.pages.state==RECEIVING); // progress kept for a later resume
        const uint8_t zero[8]{};assert(!e.begin(serving,t.self,zero,size,0,20000));
    }
    // Listening windows: every third committed page, no frame for LISTEN_MS.
    {
        Target t;t.store.expected=&image;assert(t.pages.start(manifest,40)==OK);assert(t.source.set(serving,8));
        Station io(image,t);ServeEngine e;uint32_t now=0;
        assert(e.begin(serving,t.self,t.nonce,size,0,20000));
        unsigned windows=0;uint32_t quietStart=0;bool quiet=false;
        while(e.active()) {
            unsigned before=io.sent;e.tick(now,io);
            for(auto& r:t.replies)e.reply(r.data(),r.size());
            t.replies.clear();
            if(e.listening && !quiet) {quiet=true;quietStart=now;++windows;}
            if(quiet && !e.listening) {quiet=false;assert(now-quietStart>=ServeEngine::LISTEN_MS);}
            if(e.listening)assert(io.sent==before);
            now+=10;
        }
        assert(e.state==ServeEngine::DONE && windows==1); // 4 pages: one window after the third
    }
    // A radio that refuses to transmit is tried again; nothing is skipped.
    for(uint32_t blocked:{30000U,60000U}) {
        struct Hot : Station {
            using Station::Station;
            uint32_t from=0,to=0,*clock=nullptr;
            bool send(const uint8_t* f,size_t n) override {
                return *clock>=from && *clock<to?false:Station::send(f,n);
            }
        };
        Target t;t.store.expected=&image;assert(t.pages.start(manifest,40)==OK);assert(t.source.set(serving,8));
        uint32_t now=0;Hot io(image,t);io.clock=&now;io.from=100;io.to=100+blocked;ServeEngine e;
        assert(e.begin(serving,t.self,t.nonce,size,0,20000));
        run(e,io,t,now);
        if(blocked<ServeEngine::SEND_PATIENCE_MS)
            assert(e.state==ServeEngine::DONE && t.pages.state==READY && e.repairs==0);
        else assert(e.state==ServeEngine::FAILED && e.failure==ServeEngine::SEND && now<=100+ServeEngine::SEND_PATIENCE_MS+20);
    }
    puts("serve engine: repairs, resume, unauthorised source, SHA refusal, read failure and stop passed");
    return 0;
}
