#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "delta_decoder.h"
#include "window_session.h"

// Image depot: images kept for neighbours, never installed here. It lives in
// the upper 4 MB of 8 MB boards (Heltec V3.2, QRP Labs), outside the
// application slots. The actual table limits each write, including resumes.
// A slot is written page by page like the
// inactive application slot, checked by SHA-256 at WINDOW_FINISH, then listed
// in the depot index, from which the station can serve it.
namespace labota {
constexpr uint32_t DEPOT_BASE=0x400000,DEPOT_SLOT_BYTES=0x200000;
constexpr unsigned DEPOT_SLOTS=2;

struct DepotRecord {
    bool complete=false;
    uint32_t size=0,board=0;
    uint8_t sha[32]{};
};
struct DepotIndex {
    DepotRecord slots[DEPOT_SLOTS];
    // Slot holding this complete image, or -1.
    int find(const uint8_t sha[32],uint32_t size) const {
        for(unsigned i=0;i<DEPOT_SLOTS;i++)
            if(slots[i].complete && slots[i].size==size && !memcmp(slots[i].sha,sha,32))return int(i);
        return -1;
    }
    static constexpr size_t RECORD_BYTES=41,BYTES=DEPOT_SLOTS*RECORD_BYTES;
    void encode(uint8_t* p) const {
        for(unsigned i=0;i<DEPOT_SLOTS;i++,p+=RECORD_BYTES) {
            p[0]=slots[i].complete?1:0;put32(p+1,slots[i].size);put32(p+5,slots[i].board);memcpy(p+9,slots[i].sha,32);
        }
    }
    bool decode(const uint8_t* p,size_t n) {
        if(n!=BYTES)return false;
        for(unsigned i=0;i<DEPOT_SLOTS;i++,p+=RECORD_BYTES) {
            if(p[0]>1)return false;
            slots[i].complete=p[0];slots[i].size=get32(p+1);slots[i].board=get32(p+5);memcpy(slots[i].sha,p+9,32);
            if(slots[i].complete && (!slots[i].size || slots[i].size>DEPOT_SLOT_BYTES || !knownBoard(slots[i].board)))return false;
        }
        return true;
    }
};

// Flash and durable storage behind a depot slot (ESP partitions and NVS on a
// board, memory in host tests). Offsets are relative to the slot.
struct DepotIo {
    virtual ~DepotIo()=default;
    virtual uint32_t slotBytes() const=0;
    // Patches for this station: room per slot (0: none) and application slot size.
    virtual uint32_t patchBytes(unsigned) const {return 0;}
    virtual uint32_t applicationBytes() const {return 0;}
    virtual bool erase(unsigned slot,uint32_t offset,size_t n)=0;
    virtual bool write(unsigned slot,uint32_t offset,const uint8_t* data,size_t n)=0;
    virtual bool read(unsigned slot,uint32_t offset,uint8_t* out,size_t n)=0;
    virtual bool hash(unsigned slot,uint32_t size,uint8_t sha[32])=0;
    virtual bool loadCheckpoint(unsigned slot,uint8_t* record,size_t n)=0;
    virtual bool saveCheckpoint(unsigned slot,const uint8_t* record,size_t n)=0;
    virtual bool clearCheckpoint(unsigned slot)=0;
    virtual bool loadIndex(DepotIndex& index)=0;
    virtual bool saveIndex(const DepotIndex& index)=0;
};

class WindowDepotStore : public WindowStore {
    DepotIo& io;
    unsigned slot=0;
    // "DEP1": complete image. "DEP2": patch, followed by the final image size.
    static constexpr uint32_t MAGIC=0x44455031,MAGIC_DELTA=0x44455032;
    static constexpr size_t CHECKPOINT=48,CHECKPOINT_DELTA=52;
    // Every record of the container is present and the last one ends it. The
    // content is checked when the patch is applied.
    bool wholeContainer(uint32_t size) {
        uint32_t at=0;uint8_t head[2];
        while(at<size) {
            if(size-at<2 || !io.read(slot,at,head,2))return false;
            const uint32_t n=(uint32_t(head[0])<<8)|head[1];
            if(!n || n>DeltaDecoder::MAX_DEFLATE || n>size-at-2)return false;
            at+=2+n;
        }
        return size!=0;
    }
    bool markSlot(bool complete,const WindowManifest& m) {
        DepotIndex index;
        if(!io.loadIndex(index))index={};
        index.slots[slot]={};
        if(complete) {index.slots[slot].complete=true;index.slots[slot].size=m.size;index.slots[slot].board=m.board;memcpy(index.slots[slot].sha,m.sha,32);}
        return io.saveIndex(index);
    }
public:
    explicit WindowDepotStore(DepotIo& depotIo):io(depotIo) {}
    bool select(unsigned which) {if(which>=DEPOT_SLOTS)return false;slot=which;return true;}
    unsigned selected() const {return slot;}
    uint32_t capacity() const override {return io.slotBytes();}
    bool acceptsDelta(uint32_t patch,uint32_t image) const override {
        return patch<=io.patchBytes(slot) && image<=io.applicationBytes();
    }
    bool load(WindowManifest& manifest,uint32_t& committed) override {
        uint8_t r[CHECKPOINT_DELTA];
        const bool delta=io.loadCheckpoint(slot,r,CHECKPOINT_DELTA);
        if(!delta && !io.loadCheckpoint(slot,r,CHECKPOINT))return false;
        if(get32(r)!=(delta?MAGIC_DELTA:MAGIC))return false;
        WindowManifest saved;saved.size=get32(r+4);committed=get32(r+8);saved.board=get32(r+12);memcpy(saved.sha,r+16,32);
        if(delta) {saved.coding=WindowManifest::DELTA_PAGES;saved.imageSize=get32(r+48);}
        if(!saved.size || !saved.decodedSize() || committed>saved.size || !knownBoard(saved.board))return false;
        if(!(delta?acceptsDelta(saved.size,saved.imageSize):saved.size<=capacity()))return false;
        manifest=saved;return true;
    }
    bool checkpoint(const WindowManifest& manifest,uint32_t committed) override {
        const bool delta=manifest.coding==WindowManifest::DELTA_PAGES;
        if((!delta && manifest.coding!=WindowManifest::PLAIN) || !manifest.size ||
           !(delta?acceptsDelta(manifest.size,manifest.imageSize):manifest.size<=capacity()))return false;
        // A slot being rewritten is no longer servable.
        if(committed==0 && !markSlot(false,manifest))return false;
        uint8_t r[CHECKPOINT_DELTA]{};put32(r,delta?MAGIC_DELTA:MAGIC);put32(r+4,manifest.size);put32(r+8,committed);
        put32(r+12,manifest.board);memcpy(r+16,manifest.sha,32);
        if(delta)put32(r+48,manifest.imageSize);
        return io.saveCheckpoint(slot,r,delta?CHECKPOINT_DELTA:CHECKPOINT);
    }
    bool page(uint32_t offset,const uint8_t* data,size_t n) override {
        const uint32_t room=std::max(capacity(),io.patchBytes(slot));
        return offset%PAGE_BYTES==0 && n && n<=PAGE_BYTES && room>=PAGE_BYTES && offset<=room-PAGE_BYTES &&
            io.erase(slot,offset,PAGE_BYTES) && io.write(slot,offset,data,n);
    }
    bool same(uint32_t offset,const uint8_t* data,size_t n) override {
        uint8_t back[WindowGeometry::MAX_CHUNK];
        return n<=sizeof back && io.read(slot,offset,back,n) && !memcmp(data,back,n);
    }
    bool finish(const WindowManifest& manifest) override {
        // A patch is not an image: it stays out of the index and is never served.
        if(manifest.coding==WindowManifest::DELTA_PAGES)return wholeContainer(manifest.size);
        uint8_t sha[32];
        return io.hash(slot,manifest.size,sha) && !memcmp(sha,manifest.sha,32) && markSlot(true,manifest);
    }
    bool activate(const WindowManifest&) override {return false;} // a depot image is never installed here
    bool discard() override {return io.clearCheckpoint(slot);}
};
}
