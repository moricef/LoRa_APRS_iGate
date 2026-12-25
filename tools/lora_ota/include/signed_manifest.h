#pragma once
// Operator-signed package manifest, format v1 (168 bytes, big-endian).
//
//   0   1  format version (1)
//   1   1  key id
//   2   1  package type: 0 complete image, 1 delta (patch to the base image)
//   3   1  flags (0)
//   4   4  board id (TGG2, HLV3, QRLP)
//   8   4  size of the final decoded image
//  12  32  SHA-256 of the final image
//  44  32  SHA-256 of the base image (zero for a complete image)
//  76   4  issue time, UTC seconds (carried, not enforced in v1)
//  80  24  firmware version, printable ASCII padded with NUL, at least one character
// 104  64  Ed25519 signature (RFC 8032) of MANIFEST_DOMAIN followed by bytes 0..103
//
// The HMAC of the OTA command authenticates the controller; this signature
// authorises the image, whichever station supplies its bytes.
#include "window_session.h"
#include "monocypher-ed25519.h"

namespace labota {
constexpr uint8_t MANIFEST_OP=43;
constexpr size_t MANIFEST_BYTES=168,MANIFEST_SIGNED=104,MANIFEST_VERSION=24;
constexpr uint8_t MANIFEST_FORMAT=1,PACKAGE_COMPLETE=0,PACKAGE_DELTA=1;
// Capability probe in GET_STATUS, like SERVE_REPORTS_V1. Old firmware echoes
// the offset but never reports this value as its written byte count.
constexpr uint32_t SIGNED_MANIFEST_V1=0x534D4601;
// DELTA_STATUS (44) reply: version 1, then the room for a patch in bytes (0:
// none on this board or partition table). Older firmware refuses the operation.
constexpr uint8_t DELTA_STATUS=44,DELTA_VERSION=1;
// DELTA_APPLY (45), offset = patch size: rebuilds the image in the inactive
// application slot from a received patch. Repeated, it reports the progress:
// state (delta_apply.h), then image bytes written. WINDOW_ACTIVATE follows.
constexpr uint8_t DELTA_APPLY=45;
constexpr char MANIFEST_DOMAIN[]="LORA-APRS-OTA-MANIFEST-v1";
constexpr size_t MANIFEST_DOMAIN_BYTES=sizeof MANIFEST_DOMAIN-1;
constexpr unsigned SIGNING_KEY_SLOTS=2;

struct SigningKey {
    bool present=false;
    uint8_t id=0;
    uint8_t publicKey[32]{};
};
struct Keyring {
    SigningKey slots[SIGNING_KEY_SLOTS];
    const SigningKey* find(uint8_t id) const {
        for(const auto& k:slots)if(k.present && k.id==id)return &k;
        return nullptr;
    }
};

inline bool manifestVersionValid(const uint8_t* v) {
    size_t n=0;
    while(n<MANIFEST_VERSION && v[n])++n;
    if(!n)return false;
    for(size_t i=0;i<n;++i)if(v[i]<0x20 || v[i]>0x7e)return false;
    for(size_t i=n;i<MANIFEST_VERSION;++i)if(v[i])return false; // no hidden bytes after the NUL
    return true;
}

// Fields only, no signature. Board is any known board: the caller decides
// which board it accepts (its own, or any for an image depot).
inline Status manifestFields(const uint8_t* m,size_t n) {
    if(n!=MANIFEST_BYTES)return FORMAT;
    if(m[0]!=MANIFEST_FORMAT)return UNSUPPORTED;
    if(m[2]>PACKAGE_DELTA || m[3])return FORMAT;
    if(!knownBoard(get32(m+4)) || !get32(m+8))return FORMAT;
    uint8_t base=0;
    for(int i=0;i<32;++i)base|=m[44+i];
    if((m[2]==PACKAGE_DELTA)!=(base!=0))return FORMAT; // only a delta has a base, and it must
    return manifestVersionValid(m+80)?OK:FORMAT;
}

// Checks the fields, then the signature with the key named by the manifest.
// A key missing from the keyring (never installed or removed) gives KEY.
inline Status verifyManifest(const uint8_t* m,size_t n,const Keyring& keys) {
    Status fields=manifestFields(m,n);
    if(fields!=OK)return fields;
    const SigningKey* key=keys.find(m[1]);
    if(!key)return KEY;
    uint8_t message[MANIFEST_DOMAIN_BYTES+MANIFEST_SIGNED];
    memcpy(message,MANIFEST_DOMAIN,MANIFEST_DOMAIN_BYTES);
    memcpy(message+MANIFEST_DOMAIN_BYTES,m,MANIFEST_SIGNED);
    return crypto_ed25519_check(m+MANIFEST_SIGNED,key->publicKey,message,sizeof message)==0?OK:SIGNATURE;
}

// A transfer is covered by a manifest when its decoded image is the signed one
// and it is of the signed kind: a complete image or a patch.
inline Status manifestCovers(const uint8_t* m,const WindowManifest& w) {
    if(get32(m+4)!=w.board)return WRONG_BOARD;
    if((m[2]==PACKAGE_DELTA)!=(w.coding==WindowManifest::DELTA_PAGES))return MISMATCH;
    return get32(m+8)==w.decodedSize() && !memcmp(m+12,w.sha,32)?OK:MISMATCH;
}

// For REACTIVATE: the candidate kept in NVS is the signed image of this board.
inline Status manifestNames(const uint8_t* m,uint32_t board,uint32_t size,const uint8_t sha[32]) {
    if(get32(m+4)!=board)return WRONG_BOARD;
    return get32(m+8)==size && !memcmp(m+12,sha,32)?OK:MISMATCH;
}
}
