#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include "delta_decoder.h"
#include "page_inflater.h"
#include "window_session.h"

// Image depot: images kept for neighbours, never installed here. It lives in
// the upper 4 MB of 8 MB boards (Heltec V3.2, QRP Labs), outside the
// application slots. The actual table limits each write, including resumes.
// A slot is written page by page like the
// inactive application slot, checked by SHA-256 at WINDOW_FINISH, then listed
// in the depot index, from which the station can serve it. An image may be kept
// as the compressed container it was sent in (page_inflater.h): it is served as
// is, or decoded page by page for a target that takes plain images only.
namespace labota {
constexpr uint32_t DEPOT_BASE=0x400000,DEPOT_SLOT_BYTES=0x200000;
constexpr unsigned DEPOT_SLOTS=2;

struct DepotRecord {
    bool complete=false;
    uint32_t size=0,board=0; // size and sha describe the image itself
    uint8_t sha[32]{};
    uint32_t stream=0;       // bytes of its compressed container, 0 for a plain image
};
struct DepotIndex {
    DepotRecord slots[DEPOT_SLOTS];
    // Slot holding this complete image, or -1.
    int find(const uint8_t sha[32],uint32_t size) const {
        for(unsigned i=0;i<DEPOT_SLOTS;i++)
            if(slots[i].complete && slots[i].size==size && !memcmp(slots[i].sha,sha,32))return int(i);
        return -1;
    }
    // Slot holding this image as a container of this size, or -1.
    int findStream(const uint8_t sha[32],uint32_t stream) const {
        for(unsigned i=0;i<DEPOT_SLOTS;i++)
            if(stream && slots[i].complete && slots[i].stream==stream && !memcmp(slots[i].sha,sha,32))return int(i);
        return -1;
    }
    bool hasStream() const {for(auto& s:slots)if(s.complete && s.stream)return true;return false;}
    // EXTENDED_BYTES adds the container size of each slot. Earlier firmware
    // reads BYTES only, and ignores an index of any other length.
    static constexpr size_t RECORD_BYTES=41,BYTES=DEPOT_SLOTS*RECORD_BYTES,EXTENDED_BYTES=BYTES+DEPOT_SLOTS*4;
    void encodeExtended(uint8_t* p) const {
        encode(p);
        for(unsigned i=0;i<DEPOT_SLOTS;i++)put32(p+BYTES+4*i,slots[i].stream);
    }
    void encode(uint8_t* p) const {
        for(unsigned i=0;i<DEPOT_SLOTS;i++,p+=RECORD_BYTES) {
            p[0]=slots[i].complete?1:0;put32(p+1,slots[i].size);put32(p+5,slots[i].board);memcpy(p+9,slots[i].sha,32);
        }
    }
    bool decode(const uint8_t* p,size_t n) {
        if(n!=BYTES && n!=EXTENDED_BYTES)return false;
        const uint8_t* streams=n==EXTENDED_BYTES?p+BYTES:nullptr;
        for(unsigned i=0;i<DEPOT_SLOTS;i++,p+=RECORD_BYTES) {
            if(p[0]>1)return false;
            slots[i].complete=p[0];slots[i].size=get32(p+1);slots[i].board=get32(p+5);memcpy(slots[i].sha,p+9,32);
            slots[i].stream=streams?get32(streams+4*i):0;
            if(slots[i].stream>DEPOT_SLOT_BYTES)return false;
            if(slots[i].complete && (!slots[i].size || slots[i].size>DEPOT_SLOT_BYTES || !knownBoard(slots[i].board)))return false;
        }
        return true;
    }
};

class DepotImage;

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
    // Raw deflate of one page: bytes produced, or SIZE_MAX on any error.
    virtual size_t inflate(uint8_t*,size_t,const uint8_t*,size_t) {return SIZE_MAX;}
    // SHA-256 of an image kept as a container.
    virtual bool hashDecoded(DepotImage&,uint8_t*) {return false;}
    virtual bool loadCheckpoint(unsigned slot,uint8_t* record,size_t n)=0;
    virtual bool saveCheckpoint(unsigned slot,const uint8_t* record,size_t n)=0;
    virtual bool clearCheckpoint(unsigned slot)=0;
    virtual bool loadIndex(DepotIndex& index)=0;
    virtual bool saveIndex(const DepotIndex& index)=0;
};

// Plain view of an image kept as a container. Reading forward decodes each
// page once; reading back starts again from the first record.
class DepotImage {
    DepotIo& io;
    unsigned slot;
    uint32_t stream,size,at=0,next=0,held=UINT32_MAX;
    uint8_t record[PageInflater::MAX_RECORD]{},decoded[PAGE_BYTES]{};
public:
    DepotImage(DepotIo& depotIo,unsigned which,uint32_t streamBytes,uint32_t imageBytes):
        io(depotIo),slot(which),stream(streamBytes),size(imageBytes) {}
    uint32_t bytes() const {return size;}
    size_t pageBytes(uint32_t base) const {return base<size?std::min(PAGE_BYTES,size-base):0;}
    // The decoded page starting at this image offset, or null.
    const uint8_t* page(uint32_t base) {
        if(base%PAGE_BYTES || base>=size)return nullptr;
        if(base==held)return decoded;
        if(base<next)at=next=0;
        held=UINT32_MAX;
        for(;;) {
            uint8_t head[2];
            if(at>stream || stream-at<2 || !io.read(slot,at,head,2))return nullptr;
            const uint32_t n=(uint32_t(head[0])<<8)|head[1];
            if(!n || 2+n>PageInflater::MAX_RECORD || n>stream-at-2)return nullptr;
            const bool wanted=next==base;
            if(wanted && (!io.read(slot,at+2,record,n) || io.inflate(decoded,pageBytes(base),record,n)!=pageBytes(base)))return nullptr;
            at+=2+n;next+=PAGE_BYTES;
            if(wanted) {held=base;return decoded;}
        }
    }
    bool read(uint32_t offset,uint8_t* out,size_t n) {
        const uint32_t base=offset-offset%PAGE_BYTES;
        const uint8_t* p=page(base);
        if(!p || offset-base+n>pageBytes(base))return false;
        memcpy(out,p+(offset-base),n);return true;
    }
    // After the last page: nothing follows its record.
    bool ended() const {return next>=size && at==stream;}
};

class WindowDepotStore : public WindowStore {
    DepotIo& io;
    unsigned slot=0;
    // "DEP1": plain image. "DEP2": patch, "DEP3": compressed image, both
    // followed by the final image size.
    static constexpr uint32_t MAGIC=0x44455031,MAGIC_DELTA=0x44455032,MAGIC_CODED=0x44455033;
    static constexpr size_t CHECKPOINT=48,CHECKPOINT_LONG=52;
    bool fits(const WindowManifest& m) const {
        if(!m.size || !m.decodedSize())return false;
        if(m.coding==WindowManifest::DELTA_PAGES)return acceptsDelta(m.size,m.imageSize);
        return m.size<=capacity() && m.decodedSize()<=capacity();
    }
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
        if(complete) {index.slots[slot].complete=true;index.slots[slot].size=m.decodedSize();index.slots[slot].board=m.board;memcpy(index.slots[slot].sha,m.sha,32);
            if(m.coding==WindowManifest::DEFLATE_PAGES)index.slots[slot].stream=m.size;}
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
        uint8_t r[CHECKPOINT_LONG];
        const bool longer=io.loadCheckpoint(slot,r,CHECKPOINT_LONG);
        if(!longer && !io.loadCheckpoint(slot,r,CHECKPOINT))return false;
        const uint32_t magic=get32(r);
        if(longer?magic!=MAGIC_DELTA && magic!=MAGIC_CODED:magic!=MAGIC)return false;
        WindowManifest saved;saved.size=get32(r+4);committed=get32(r+8);saved.board=get32(r+12);memcpy(saved.sha,r+16,32);
        if(longer) {
            saved.coding=magic==MAGIC_DELTA?WindowManifest::DELTA_PAGES:WindowManifest::DEFLATE_PAGES;
            saved.imageSize=get32(r+48);
        }
        if(!fits(saved) || committed>saved.size || !knownBoard(saved.board))return false;
        manifest=saved;return true;
    }
    bool checkpoint(const WindowManifest& manifest,uint32_t committed) override {
        const bool longer=manifest.coding!=WindowManifest::PLAIN;
        if(manifest.coding>WindowManifest::DELTA_PAGES || !fits(manifest))return false;
        // A slot being rewritten is no longer servable.
        if(committed==0 && !markSlot(false,manifest))return false;
        uint8_t r[CHECKPOINT_LONG]{};
        put32(r,!longer?MAGIC:manifest.coding==WindowManifest::DELTA_PAGES?MAGIC_DELTA:MAGIC_CODED);put32(r+4,manifest.size);put32(r+8,committed);
        put32(r+12,manifest.board);memcpy(r+16,manifest.sha,32);
        if(longer)put32(r+48,manifest.imageSize);
        return io.saveCheckpoint(slot,r,longer?CHECKPOINT_LONG:CHECKPOINT);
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
        if(manifest.coding==WindowManifest::DEFLATE_PAGES) {
            // The signed SHA-256 is that of the image: decode it all, once.
            std::unique_ptr<DepotImage> image(new(std::nothrow) DepotImage(io,slot,manifest.size,manifest.imageSize));
            return image && io.hashDecoded(*image,sha) && image->ended() && !memcmp(sha,manifest.sha,32) && markSlot(true,manifest);
        }
        return io.hash(slot,manifest.size,sha) && !memcmp(sha,manifest.sha,32) && markSlot(true,manifest);
    }
    bool activate(const WindowManifest&) override {return false;} // a depot image is never installed here
    bool discard() override {return io.clearCheckpoint(slot);}
};
}
