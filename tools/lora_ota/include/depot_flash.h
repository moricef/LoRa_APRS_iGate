#pragma once
#include <Preferences.h>
#include <esp_flash.h>
#include <esp_partition.h>
#include "depot_store.h"
#include "flash_store.h"

// The depot slots of an 8 MB board, registered at boot as logical partitions
// above the partition table, so every access keeps partition bounds checks.
// Enabled only when both the image header and the chip report 8 MB or more.
namespace labota {
class EspDepot : public DepotIo {
    const esp_partition_t* parts[DEPOT_SLOTS]{};
    static void key(char out[4],const char* prefix,unsigned slot) {out[0]=prefix[0];out[1]=prefix[1];out[2]=char('0'+slot);out[3]=0;}
public:
    bool available=false;
    bool begin() {
        uint32_t header=0,physical=0;
        const uint32_t needed=DEPOT_BASE+DEPOT_SLOTS*DEPOT_SLOT_BYTES;
        if(esp_flash_get_size(esp_flash_default_chip,&header)!=ESP_OK || header<needed)return false;
        if(esp_flash_get_physical_size(esp_flash_default_chip,&physical)!=ESP_OK || physical<needed)return false;
        static const char* labels[DEPOT_SLOTS]={"depot0","depot1"};
        for(unsigned i=0;i<DEPOT_SLOTS;i++)
            if(esp_partition_register_external(esp_flash_default_chip,DEPOT_BASE+i*DEPOT_SLOT_BYTES,DEPOT_SLOT_BYTES,
                    labels[i],ESP_PARTITION_TYPE_DATA,esp_partition_subtype_t(0x40),&parts[i])!=ESP_OK)return false;
        available=true;return true;
    }
    const esp_partition_t* partition(unsigned slot) const {return available && slot<DEPOT_SLOTS?parts[slot]:nullptr;}
    bool erase(unsigned s,uint32_t o,size_t n) override {auto p=partition(s);return p && esp_partition_erase_range(p,o,n)==ESP_OK;}
    bool write(unsigned s,uint32_t o,const uint8_t* d,size_t n) override {auto p=partition(s);return p && esp_partition_write(p,o,d,n)==ESP_OK;}
    bool read(unsigned s,uint32_t o,uint8_t* out,size_t n) override {auto p=partition(s);return p && esp_partition_read(p,o,out,n)==ESP_OK;}
    bool hash(unsigned s,uint32_t size,uint8_t sha[32]) override {auto p=partition(s);return p && hashPartition(p,size,sha);}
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
        uint8_t b[DepotIndex::BYTES];Preferences p;if(!p.begin("ota-depot",true))return false;
        bool ok=p.getBytesLength("index")==sizeof b && p.getBytes("index",b,sizeof b)==sizeof b;p.end();
        return ok && index.decode(b,sizeof b);
    }
    bool saveIndex(const DepotIndex& index) override {
        uint8_t b[DepotIndex::BYTES];index.encode(b);Preferences p;if(!p.begin("ota-depot",false))return false;
        bool ok=p.putBytes("index",b,sizeof b)==sizeof b;p.end();return ok;
    }
};
}
