#include "ota_signing.h"
#ifdef ENABLE_RF_OTA
#include <nvs.h>
#include "remote_auth.h"

namespace OTA_SIGNING {
namespace {
constexpr char kNamespace[]="ota-sign";
constexpr char kRequired[]="required";
const char* const kSlotKeys[labota::SIGNING_KEY_SLOTS]={"key1","key2"};
constexpr size_t kRecord=33; // key id, then the public key

int base64UrlValue(char c) {
    if(c>='A' && c<='Z')return c-'A';
    if(c>='a' && c<='z')return c-'a'+26;
    if(c>='0' && c<='9')return c-'0'+52;
    if(c=='-')return 62;
    if(c=='_')return 63;
    return -1;
}
// Exactly 32 bytes: 43 characters, the last carrying 4 bits with 2 zero bits.
bool decodeKey(const String& text,uint8_t out[32]) {
    if(text.length()!=43)return false;
    uint32_t bits=0;int count=0;size_t n=0;
    for(size_t i=0;i<43;++i) {
        int v=base64UrlValue(text[i]);
        if(v<0)return false;
        bits=(bits<<6)|uint32_t(v);count+=6;
        if(count>=8) {count-=8;if(n<32)out[n++]=uint8_t(bits>>count);}
    }
    return n==32 && (bits&((1u<<count)-1))==0;
}
bool readRecord(nvs_handle_t h,unsigned slot,uint8_t record[kRecord],bool& present) {
    size_t size=kRecord;
    esp_err_t e=nvs_get_blob(h,kSlotKeys[slot],record,&size);
    if(e==ESP_ERR_NVS_NOT_FOUND) {present=false;return true;}
    present=true;
    return e==ESP_OK && size==kRecord && record[0]!=0;
}
}

Slot readSlot(unsigned slot,labota::SigningKey& key) {
    key=labota::SigningKey();
    if(slot>=labota::SIGNING_KEY_SLOTS)return Slot::Unreadable;
    nvs_handle_t h;
    esp_err_t e=nvs_open(kNamespace,NVS_READONLY,&h);
    if(e==ESP_ERR_NVS_NOT_FOUND)return Slot::Empty;
    if(e!=ESP_OK)return Slot::Unreadable;
    uint8_t record[kRecord];bool present=false;
    const bool ok=readRecord(h,slot,record,present);
    nvs_close(h);
    if(!ok)return Slot::Unreadable;
    if(!present)return Slot::Empty;
    key.present=true;key.id=record[0];memcpy(key.publicKey,record+1,32);
    return Slot::Installed;
}

Policy policy() {
    nvs_handle_t h;
    esp_err_t e=nvs_open(kNamespace,NVS_READONLY,&h);
    if(e==ESP_ERR_NVS_NOT_FOUND)return Policy::Optional; // never configured
    if(e!=ESP_OK)return Policy::Unreadable;
    uint8_t value=0;
    e=nvs_get_u8(h,kRequired,&value);
    nvs_close(h);
    if(e==ESP_ERR_NVS_NOT_FOUND)return Policy::Optional;
    if(e!=ESP_OK || value>1)return Policy::Unreadable;
    return value?Policy::Required:Policy::Optional;
}

bool setRequired(bool required) {
    nvs_handle_t h;
    if(nvs_open(kNamespace,NVS_READWRITE,&h)!=ESP_OK)return false;
    bool ok=nvs_set_u8(h,kRequired,required?1:0)==ESP_OK && nvs_commit(h)==ESP_OK;
    nvs_close(h);
    return ok && policy()==(required?Policy::Required:Policy::Optional);
}

bool loadKeyring(labota::Keyring& keys) {
    keys=labota::Keyring();
    nvs_handle_t h;
    esp_err_t e=nvs_open(kNamespace,NVS_READONLY,&h);
    if(e==ESP_ERR_NVS_NOT_FOUND)return true;
    if(e!=ESP_OK)return false;
    bool ok=true;
    for(unsigned slot=0;slot<labota::SIGNING_KEY_SLOTS && ok;++slot) {
        uint8_t record[kRecord];bool present=false;
        ok=readRecord(h,slot,record,present);
        if(ok && present) {
            keys.slots[slot].present=true;keys.slots[slot].id=record[0];
            memcpy(keys.slots[slot].publicKey,record+1,32);
        }
    }
    nvs_close(h);
    if(!ok)keys=labota::Keyring();
    return ok;
}

const char* setKey(unsigned slot,uint8_t id,const String& publicKey) {
    if(slot>=labota::SIGNING_KEY_SLOTS)return "Key slot must be 1 or 2";
    if(id==0)return "Key id must be 1-255";
    uint8_t record[kRecord];record[0]=id;
    if(!decodeKey(publicKey,record+1))return "Public key must be 32 bytes encoded as 43 Base64URL characters without padding";
    // Only the other slot matters: this one is replaced, even if unreadable.
    for(unsigned other=0;other<labota::SIGNING_KEY_SLOTS;++other) {
        if(other==slot)continue;
        labota::SigningKey key;
        const Slot state=readSlot(other,key);
        if(state==Slot::Unreadable)return other==0?"Key slot 1 cannot be read: remove it first":"Key slot 2 cannot be read: remove it first";
        if(state==Slot::Installed && key.id==id)return "Key id already used by the other slot";
    }
    nvs_handle_t h;
    if(nvs_open(kNamespace,NVS_READWRITE,&h)!=ESP_OK)return "Could not open key storage";
    bool ok=nvs_set_blob(h,kSlotKeys[slot],record,kRecord)==ESP_OK && nvs_commit(h)==ESP_OK;
    nvs_close(h);
    return ok?nullptr:"Could not save the key";
}

bool clearKey(unsigned slot) {
    if(slot>=labota::SIGNING_KEY_SLOTS)return false;
    nvs_handle_t h;
    esp_err_t e=nvs_open(kNamespace,NVS_READWRITE,&h);
    if(e!=ESP_OK)return false;
    e=nvs_erase_key(h,kSlotKeys[slot]);
    bool ok=(e==ESP_OK || e==ESP_ERR_NVS_NOT_FOUND) && nvs_commit(h)==ESP_OK;
    nvs_close(h);
    return ok;
}

#ifdef RFOTA_DIAGNOSTICS
bool corruptForTest(bool policy) {
    nvs_handle_t h;
    if(nvs_open(kNamespace,NVS_READWRITE,&h)!=ESP_OK)return false;
    static const uint8_t shortRecord[5]={1,2,3,4,5};
    bool ok=(policy?nvs_set_u8(h,kRequired,2):nvs_set_blob(h,kSlotKeys[0],shortRecord,sizeof shortRecord))==ESP_OK &&
            nvs_commit(h)==ESP_OK;
    nvs_close(h);
    return ok;
}
#endif

Slot slotState(unsigned slot) {
    labota::SigningKey key;
    return readSlot(slot,key);
}

String fingerprint(unsigned slot) {
    labota::SigningKey key;
    if(readSlot(slot,key)!=Slot::Installed)return "";
    return REMOTE_AUTH::keyFingerprint(key.publicKey);
}

uint8_t keyId(unsigned slot) {
    labota::SigningKey key;
    return readSlot(slot,key)==Slot::Installed?key.id:0;
}
}
#endif
