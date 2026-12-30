#pragma once
#include <Preferences.h>
#include <esp_flash.h>
#include <esp_partition.h>
#include "depot_store.h"
#include "flash_store.h"
#include "window_flash_store.h"

// P2 names both depot partitions. Only legacy boards use dynamic partitions.
namespace labota {
class EspDepot : public DepotIo {
    const esp_partition_t* parts[DEPOT_SLOTS]{};
    const esp_partition_t* patch=nullptr; // 4 MB boards: delta0 of table P2
    uint32_t application=0;
    // Storage of a slot: the depot, or the patch partition as slot 0.
    const esp_partition_t* area(unsigned slot) const {return available?partition(slot):slot==0?patch:nullptr;}
    static void key(char out[4],const char* prefix,unsigned slot) {out[0]=prefix[0];out[1]=prefix[1];out[2]=char('0'+slot);out[3]=0;}
public:
    bool available=false;
    uint32_t slotBytes() const override {return available?parts[0]->size:0;}
    uint32_t patchBytes(unsigned slot) const override {auto p=area(slot);return p?p->size:0;}
    uint32_t applicationBytes() const override {return application;}
    bool begin() {
        available=false;patch=nullptr;application=0;
        uint32_t header=0,physical=0;
        if(esp_flash_get_size(esp_flash_default_chip,&header)!=ESP_OK ||
           esp_flash_get_physical_size(esp_flash_default_chip,&physical)!=ESP_OK)return false;
        const auto find=[](const char* label) {
            return esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_ANY,label);
        };
        const auto* first=find("delta0");
        const auto* second=find("delta1");
        parts[0]=find("depot0");parts[1]=find("depot1");
        const auto* a=esp_ota_get_running_partition();
        const auto* b=esp_ota_get_next_update_partition(nullptr);
        if(!a || !b || a->size!=b->size)return false;
        const bool small=BOARD==0x54474732;
        const uint32_t needed=small?0x400000:0x800000;
        if(header<needed || physical<needed)return false;
        const bool declared=first || second || parts[0] || parts[1];
        const uint32_t size=declared && small?0x1d0000:0x1e0000;
        if(a->size!=size || !((a->address==0x10000 && b->address==0x10000+size) ||
            (b->address==0x10000 && a->address==0x10000+size)))return false;
        if(declared) {
            if(!first || first->subtype!=0x41)return false;
            if(small) {
                if(second || parts[0] || parts[1] || first->address!=0x3b0000 || first->size!=0x38000)return false;
            } else {
                if(!second || second->subtype!=0x41 || first->size!=0x20000 || second->size!=0x20000 ||
                   first->address!=0x5e0000 || second->address!=0x7e0000)return false;
                for(unsigned i=0;i<DEPOT_SLOTS;i++)
                    if(!parts[i] || parts[i]->subtype!=0x40 || parts[i]->size!=size ||
                       parts[i]->address!=DEPOT_BASE+i*DEPOT_SLOT_BYTES)return false;
            }
        } else if(!small) {
            static const char* labels[DEPOT_SLOTS]={"depot0","depot1"};
            for(unsigned i=0;i<DEPOT_SLOTS;i++)
                if(esp_partition_register_external(esp_flash_default_chip,DEPOT_BASE+i*DEPOT_SLOT_BYTES,DEPOT_SLOT_BYTES,
                       labels[i],ESP_PARTITION_TYPE_DATA,esp_partition_subtype_t(0x40),&parts[i])!=ESP_OK)return false;
        }
        available=!small;application=size;
        if(small)patch=first; // null with the legacy table
        Serial.printf("[RFOTA] Layout=%s app=%lu delta=%lu depot=2x%lu\n",declared?"P2":"legacy",
            (unsigned long)size,(unsigned long)((first?first->size:0)+(second?second->size:0)),(unsigned long)slotBytes());
        return true;
    }
    const esp_partition_t* partition(unsigned slot) const {return available && slot<DEPOT_SLOTS?parts[slot]:nullptr;}
    bool erase(unsigned s,uint32_t o,size_t n) override {auto p=area(s);return p && esp_partition_erase_range(p,o,n)==ESP_OK;}
    bool write(unsigned s,uint32_t o,const uint8_t* d,size_t n) override {auto p=area(s);return p && esp_partition_write(p,o,d,n)==ESP_OK;}
    bool read(unsigned s,uint32_t o,uint8_t* out,size_t n) override {auto p=area(s);return p && esp_partition_read(p,o,out,n)==ESP_OK;}
    bool hash(unsigned s,uint32_t size,uint8_t sha[32]) override {auto p=area(s);return p && hashPartition(p,size,sha);}
    size_t inflate(uint8_t* out,size_t c,const uint8_t* in,size_t n) override {return WindowFlashStore::inflateRom(nullptr,out,c,in,n);}
    bool hashDecoded(DepotImage& image,uint8_t* sha) override {
        mbedtls_sha256_context ctx;mbedtls_sha256_init(&ctx);
        bool ok=mbedtls_sha256_starts_ret(&ctx,0)==0;
        for(uint32_t at=0;at<image.bytes() && ok;at+=PAGE_BYTES) {
            const uint8_t* p=image.page(at);
            ok=p && mbedtls_sha256_update_ret(&ctx,p,image.pageBytes(at))==0;
        }
        ok=ok && mbedtls_sha256_finish_ret(&ctx,sha)==0;
        mbedtls_sha256_free(&ctx);return ok;
    }
    bool loadCheckpoint(unsigned s,uint8_t* r,size_t n) override {
        char k[4];key(k,"cp",s);Preferences p;if(!p.begin("ota-depot",true))return false;
        bool ok=p.getBytesLength(k)==n && p.getBytes(k,r,n)==n;p.end();return ok;
    }
    bool saveCheckpoint(unsigned s,const uint8_t* r,size_t n) override {
        char k[4];key(k,"cp",s);Preferences p;if(!p.begin("ota-depot",false))return false;
        bool ok=p.putBytes(k,r,n)==n;p.end();return ok;
    }
    bool clearCheckpoint(unsigned s) override {
        char k[4];key(k,"cp",s);Preferences p;if(!p.begin("ota-depot",false))return false;
        if(p.isKey(k)) {p.remove(k);}
        p.end();return true;
    }
    bool loadIndex(DepotIndex& index) override {
        uint8_t b[DepotIndex::EXTENDED_BYTES];Preferences p;if(!p.begin("ota-depot",true))return false;
        const size_t n=p.getBytesLength("index");
        bool ok=n && n<=sizeof b && p.getBytes("index",b,n)==n;p.end();
        if(!ok || !index.decode(b,n))return false;
        for(auto& slot:index.slots)if(slot.complete && slot.size>slotBytes())slot={};
        return true;
    }
    bool saveIndex(const DepotIndex& index) override {
        // Earlier firmware must not take a container for a plain image: only an
        // index without any keeps the length it can read.
        uint8_t b[DepotIndex::EXTENDED_BYTES];index.encodeExtended(b);
        const size_t n=index.hasStream()?DepotIndex::EXTENDED_BYTES:DepotIndex::BYTES;
        Preferences p;if(!p.begin("ota-depot",false))return false;
        bool ok=p.putBytes("index",b,n)==n;p.end();return ok;
    }
};
}
