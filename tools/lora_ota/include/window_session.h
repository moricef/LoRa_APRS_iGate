#pragma once
#include "session.h"
#include "window_geometry.h"
#include <algorithm>

namespace labota {
constexpr uint32_t PAGE_BYTES=4096, WINDOW_CHUNK=128, WINDOW_BLOCKS=32;
constexpr uint8_t WINDOW_START=15, WINDOW_DATA=16, WINDOW_QUERY=17,
                  WINDOW_FINISH=18, WINDOW_ACTIVATE=19;
// size is the transported stream. With coding 1 it is the compressed
// container of page_inflater.h, and imageSize/sha describe the decoded image.
// With coding 2 it is a patch to the running image (delta_decoder.h), kept
// whole in a depot slot or patch partition; imageSize/sha describe the result.
struct WindowManifest {
    static constexpr uint8_t PLAIN=0,DEFLATE_PAGES=1,DELTA_PAGES=2;
    uint32_t size=0;
    uint8_t sha[32]{};
    uint8_t coding=PLAIN;
    uint32_t imageSize=0;
    uint32_t board=BOARD; // board the image is built for
    uint32_t decodedSize() const {return coding==PLAIN?size:imageSize;}
    bool same(const WindowManifest& other) const {
        return size==other.size && !memcmp(sha,other.sha,32) && coding==other.coding &&
            decodedSize()==other.decodedSize() && board==other.board;
    }
};
// Boards with an OTA build: TTGO LoRa32 V2.1, Heltec V3.2, QRP Labs LightGateway Plus, T-Beam 1W.
inline bool knownBoard(uint32_t board) {
    return board==0x54474732 || board==0x484C5633 || board==0x51524C50 || board==0x54423157;
}
struct WindowStore {
    virtual ~WindowStore()=default;
    virtual uint32_t capacity() const=0;
    // Room for a patch of this size, and for the image it rebuilds.
    virtual bool acceptsDelta(uint32_t /*patch*/,uint32_t /*image*/) const {return false;}
    virtual bool load(WindowManifest&,uint32_t& committed)=0;
    // A checkpoint is durable and atomic. It follows the complete page write.
    virtual bool checkpoint(const WindowManifest&,uint32_t committed)=0;
    virtual bool page(uint32_t offset,const uint8_t*,size_t)=0;
    virtual bool same(uint32_t offset,const uint8_t*,size_t)=0;
    virtual bool finish(const WindowManifest&)=0;
    virtual bool activate(const WindowManifest&)=0;
    virtual bool discard()=0;
};
struct WindowSession {
    WindowStore& store;
    WindowManifest manifest;
    State state=IDLE;
    uint32_t written=0;
    WindowBits bits;
    WindowGeometry geometry;
    uint8_t buffer[PAGE_BYTES]{};
    bool depot=false; // receives into an image depot: any known board, never activated
    explicit WindowSession(WindowStore& s,bool depotSession=false):store(s),depot(depotSession) {}
    static uint32_t mask(uint32_t bytes) {
        uint32_t count=(bytes+WINDOW_CHUNK-1)/WINDOW_CHUNK;
        return count>=32?UINT32_MAX:count?(uint32_t(1)<<count)-1:0;
    }
    uint32_t pageSize(uint32_t base) const {
        return base<manifest.size?std::min(PAGE_BYTES,manifest.size-base):0;
    }
    WindowBits bitmap(uint32_t base) const {
        if(base%PAGE_BYTES || base>=manifest.size)return 0;
        return base<written?geometry.mask(pageSize(base)):base==written?bits:WindowBits();
    }
    Status start(const uint8_t* data,size_t n) {
        WindowGeometry wantedGeometry;
        if(!WindowGeometry::fromManifest(data,n,wantedGeometry))return FORMAT;
        // An image depot keeps images for other boards, uncompressed only, and
        // patches for this station.
        const uint32_t board=get32(data+36);
        const bool delta=n==47 && data[42]==WindowManifest::DELTA_PAGES;
        if(depot ? !knownBoard(board) || (n==47 && !(delta && board==BOARD)) : board!=BOARD)return FORMAT;
        WindowManifest wanted;wanted.size=get32(data);memcpy(wanted.sha,data+4,32);wanted.board=board;
        if(n==47) {
            wanted.coding=data[42];wanted.imageSize=get32(data+43);
            if(delta ? !depot : wanted.coding!=WindowManifest::DEFLATE_PAGES || wanted.imageSize>store.capacity())return FORMAT;
            if(!wanted.imageSize)return FORMAT;
        }
        if(!wanted.size || !(delta?store.acceptsDelta(wanted.size,wanted.imageSize):wanted.size<=store.capacity()))return FORMAT;
        if(state!=IDLE)return manifest.same(wanted) && geometry.chunk==wantedGeometry.chunk?OK:BUSY;
        WindowManifest saved;uint32_t committed=0;
        if(store.load(saved,committed)) {
            if(!saved.same(wanted))return BUSY; // explicit abort is required to replace an image
            if(committed>wanted.size || (committed!=wanted.size && committed%PAGE_BYTES))return STORAGE;
        } else {
            committed=0;
            if(!store.checkpoint(wanted,0))return STORAGE;
        }
        manifest=wanted;geometry=wantedGeometry;written=committed;bits=0;state=RECEIVING;
        memset(buffer,0xff,sizeof buffer);return OK;
    }
    Status data(uint32_t offset,const uint8_t* bytes,size_t n) {
        if(state!=RECEIVING)return ORDER;
        uint32_t inPage=offset%PAGE_BYTES;
        if(inPage%geometry.chunk || offset>=manifest.size ||
           n!=std::min(uint32_t(geometry.chunk),std::min(manifest.size-offset,PAGE_BYTES-inPage)))return FORMAT;
        if(offset<written)return n<=written-offset && store.same(offset,bytes,n)?OK:ORDER;
        if(offset-written>=PAGE_BYTES)return ORDER;
        uint32_t index=(offset-written)/geometry.chunk;
        if(bits.test(index))return !memcmp(buffer+index*geometry.chunk,bytes,n)?OK:ORDER;
        memcpy(buffer+index*geometry.chunk,bytes,n);bits.set(index);
        if(bits==geometry.mask(pageSize(written))) {
            uint32_t end=written+pageSize(written);
            if(!store.page(written,buffer,pageSize(written)) || !store.checkpoint(manifest,end)) {
                // Retry must rewrite the entire page, never advertise an uncommitted page.
                bits=0;memset(buffer,0xff,sizeof buffer);return STORAGE;
            }
            written=end;bits=0;memset(buffer,0xff,sizeof buffer);
        }
        return OK;
    }
    Status finish() {
        if(state==READY)return OK;
        if(state!=RECEIVING || written!=manifest.size)return ORDER;
        if(!store.finish(manifest))return VERIFY;
        state=READY;return OK;
    }
    // An image rebuilt from a patch and already checked against its SHA-256.
    void adopt(const WindowManifest& rebuilt) {manifest=rebuilt;written=rebuilt.size;bits=0;state=READY;}
    Status activate() {
        if(state!=READY)return ORDER;
        if(!store.activate(manifest))return STORAGE;
        state=ACTIVATING;return OK;
    }
    Status discard() {
        if(!store.discard())return STORAGE;
        state=IDLE;manifest={};written=0;bits=0;return OK;
    }
    void suspend() {state=IDLE;manifest={};written=0;bits=0;}
};
}
