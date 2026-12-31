#include "rf_ota.h"
#include "rf_route.h"
#ifdef ENABLE_RF_OTA
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include "network_manager.h"
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <esp_task_wdt.h>
#include <esp_system.h>
#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <memory>
#include "configuration.h"
#include "remote_auth.h"
#include "remote_config.h"
#include "rf_test.h"
#include "lora_utils.h"
#include "flash_store.h"
#include "profile_lease.h"
#include "ota_aprs_control.h"
#include "ota_rendezvous.h"
#include "station_utils.h"
#include "window_flash_store.h"
#include "serve_source.h"
#include "group_transfer.h"
#include "serve_engine.h"
#include "serve_reports.h"
#include "confirm_window.h"
#include "recent_answers.h"
#include "reply_pause.h"
#include "version_order.h"
#include "delta_apply.h"
#include "depot_flash.h"
#include "monocypher-ed25519.h"
#include "signed_manifest.h"
#include "ota_signing.h"
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
#include "hal/usb_serial_jtag_ll.h"
#endif

extern Configuration Config;
extern NetworkManager* networkManager;
extern String versionNumber;
extern bool isUpdatingOTA;

// Prevent Arduino from confirming an OTA image before its radio is tested.
extern "C" bool verifyRollbackLater() { return true; }

namespace {
using namespace labota;
constexpr uint8_t HELLO=6,CONFIRM=7,GET_STATUS=8,TEST_FAIL_ONCE=9,REACTIVATE=10,PREPARE_FAST=11,RETURN_NORMAL=12,TEST_REBOOT=13,NETWORK_STATUS=14;
std::atomic<bool> pending{false},armed{false};
bool radioReady=false,watchdog=false;
uint32_t statsBootId=0;
uint32_t bootAt=0,armedAt=0,lastPacket=0,rebootAt=0,helloCounter=0;
uint8_t nonce[8]{},peer[8]{};
Rendezvous rendezvous;
char rendezvousRecipient[9]{};
constexpr uint8_t RADIO_STATE=32,RENDEZVOUS=33,MAINTAIN=34,RELEASE=35;
static_assert(RETURN_NORMAL==labota::SERVED_RETURN_NORMAL,"served RETURN_NORMAL code");
labota::ServeSource serveSource;
labota::GroupTransfer groupTransfer;
// This station serving its own running image to a neighbour (SERVE, signed
// by the controller in this station's session).
constexpr uint8_t SERVE=37,SERVE_STATUS=38,SERVE_STOP=39,RESTART=40,DEPOT_SELECT=41,DEPOT_STATUS=42;
labota::ServeEngine server;
ServeReports reports;
uint8_t servedOrder[65]{};size_t servedOrderSize=0; // the SERVE being executed
ConfirmWindow confirmWindow;
RecentAnswers recentControl;
bool serving=false;
struct PartitionServeIo : labota::ServeIo {
    const esp_partition_t* part=nullptr;
    std::unique_ptr<labota::DepotImage> decoded; // a compressed depot slot, served as a plain image
    bool read(uint32_t offset,uint8_t* out,size_t size) override {
        if(decoded)return decoded->read(offset,out,size);
        return part && esp_partition_read(part,offset,out,size)==ESP_OK;
    }
    bool send(const uint8_t* frame,size_t size) override {return LoRa_Utils::sendOtaFrame(frame,size);}
} serverIo;
char serialInput[640];size_t serialLength=0;bool serialOverflow=false;

// Written just before an image is selected by a radio command. At the next
// boot it means "this pending image came over the air and needs the radio
// confirmation". Without it, the pending image was installed locally
// (ElegantOTA or USB) and is accepted as the stock firmware would.
bool markRadioActivation() {
    Preferences p;if(!p.begin("rf-ota",false))return false;
    bool ok=p.putBool("rf-activated",true)==1;p.end();return ok;
}

class CandidateStore : public FlashStore {
public:
    uint8_t digest[32]{};
    bool finish(const uint8_t sha[32]) override {
        if(!FlashStore::finish(sha))return false;
        memcpy(digest,sha,32);return true;
    }
    bool activate() override {
        Preferences p;
        if(!p.begin("rf-ota",false))return false;
        bool ok=p.putUInt("candidate",partition->address)==sizeof(uint32_t) &&
            p.putUInt("size",bytes)==sizeof(uint32_t) && p.putBytes("sha",digest,32)==32;
        p.end();return ok && markRadioActivation() && FlashStore::activate();
    }
} storage;
Session session(storage);
WindowFlashStore pageStorage;
WindowSession pages(pageStorage);
// Image depot of 8 MB boards: a second window session writing to a depot slot.
EspDepot depotIo;
WindowDepotStore depotStorage(depotIo);
WindowSession depotPages(depotStorage,true);
WindowSession* win=&pages; // session the window operations address
#ifdef RFOTA_DIAGNOSTICS
uint32_t dropWindowOnce=0;
#endif

// Operator-signed manifest (signed_manifest.h). The HMAC of each command
// authenticates the controller; the manifest authorises the image.
// Board marker read by Graywolf before it signs an image: Heltec V3 and QRP
// Labs LightGateway Plus share the ESP32-S3 image header.
const char boardMarker[]={'L','O','R','A','-','A','P','R','S','-','O','T','A','-','B','O','A','R','D',':',
    char(BOARD>>24),char((BOARD>>16)&0xff),char((BOARD>>8)&0xff),char(BOARD&0xff),0};
uint8_t sessionManifest[MANIFEST_BYTES]{};
bool sessionManifestReady=false; // verified in this authenticated session
// NVS copies, for resume and activation: application slot, depot slots, and
// the candidate that REACTIVATE may boot again.
const char* storedManifestName() {
    if(win==&pages)return "sman";
    return depotStorage.selected()==0?"dsm0":"dsm1";
}
constexpr char candidateManifestName[]="csman";
bool loadStoredManifest(const char* name,uint8_t out[MANIFEST_BYTES]) {
    Preferences p;if(!p.begin("rf-ota",true))return false;
    bool ok=p.getBytesLength(name)==MANIFEST_BYTES && p.getBytes(name,out,MANIFEST_BYTES)==MANIFEST_BYTES;
    p.end();return ok;
}
bool storeManifest(const char* name,const uint8_t* m) {
    Preferences p;if(!p.begin("rf-ota",false))return false;
    bool ok=p.putBytes(name,m,MANIFEST_BYTES)==MANIFEST_BYTES;p.end();return ok;
}
bool clearStoredManifest(const char* name) {
    Preferences p;if(!p.begin("rf-ota",false))return false;
    bool ok=p.remove(name) || p.getBytesLength(name)==0;p.end();return ok;
}
// Old START/ACTIVATE carry no manifest: refused once signatures are required.
Status legacyAllowed() {
    switch(OTA_SIGNING::policy()) {
        case OTA_SIGNING::Policy::Optional:return labota::OK;
        case OTA_SIGNING::Policy::Required:return REQUIRED;
        default:return STORAGE; // unreadable policy blocks installation
    }
}
// Verifies with the keys installed now: a key removed since the manifest
// was accepted loses its rights at once.
Status verifyWithCurrentKeys(const uint8_t* m) {
    Keyring keys;
    if(!OTA_SIGNING::loadKeyring(keys))return STORAGE;
    return verifyManifest(m,MANIFEST_BYTES,keys);
}
uint32_t copyRunningImageSha(const esp_partition_t* running,uint8_t* out);
// A patch kept in a storage slot, applied to the inactive application slot.
struct EspDeltaTarget : DeltaTarget {
    const esp_partition_t* running=nullptr;
    const esp_partition_t* inactive=nullptr;
    WindowManifest manifest;
    unsigned slot=0;
    bool readPatch(uint32_t o,uint8_t* out,size_t n) override {return depotIo.read(slot,o,out,n);}
    bool readBase(uint32_t o,uint8_t* out,size_t n) override {return esp_partition_read(running,o,out,n)==ESP_OK;}
    bool writePage(uint32_t o,const uint8_t* d,size_t n) override {
        return WindowFlashStore::writeDecoded(const_cast<esp_partition_t*>(inactive),o,d,n);
    }
    size_t inflate(uint8_t* out,size_t c,const uint8_t* in,size_t n) override {return WindowFlashStore::inflateRom(nullptr,out,c,in,n);}
    bool verify() override {return pageStorage.finish(manifest);} // SHA-256, then the ESP image checks
} deltaTarget;
DeltaApply deltaApply;
// The signature is checked again with the keys installed now, and the base
// against the running image, before the inactive slot is touched.
Status startDelta() {
    const WindowManifest& m=depotPages.manifest;
    if(win!=&depotPages || depotPages.state!=READY || m.coding!=WindowManifest::DELTA_PAGES)return ORDER;
    if(OTA_SIGNING::policy()==OTA_SIGNING::Policy::Unreadable)return STORAGE;
    uint8_t signedBytes[MANIFEST_BYTES],sha[32]{};
    if(!loadStoredManifest(storedManifestName(),signedBytes))return REQUIRED;
    Status s=verifyWithCurrentKeys(signedBytes);
    if(s!=labota::OK || (s=manifestCovers(signedBytes,m))!=labota::OK)return s;
    if(m.board!=BOARD)return WRONG_BOARD;
    deltaTarget.running=esp_ota_get_running_partition();
    const uint32_t base=copyRunningImageSha(deltaTarget.running,sha);
    if(!base || memcmp(sha,signedBytes+44,32))return WRONG_BASE;
    WindowManifest saved;uint32_t committed;
    if(pageStorage.load(saved,committed))return labota::BUSY;
    deltaTarget.inactive=pageStorage.claimForDelta(m.imageSize);
    deltaTarget.manifest=m;deltaTarget.slot=depotStorage.selected();
    // Kept as the candidate's manifest, as for a complete image.
    if(!deltaTarget.inactive || !storeManifest("sman",signedBytes) ||
       !deltaApply.begin(deltaTarget,m.size,base,m.imageSize))return STORAGE;
    Serial.printf("[RFOTA] Applying patch %lu bytes to %s, image %lu\n",(unsigned long)m.size,
        deltaTarget.inactive->label,(unsigned long)m.imageSize);
    return labota::OK;
}
// Before WINDOW_START. A new transfer records its manifest (or clears a
// stale one); a resumed transfer must present the same signed bytes.
Status signedWindowStart(const uint8_t* d,size_t n) {
    const auto policy=OTA_SIGNING::policy();
    if(policy==OTA_SIGNING::Policy::Unreadable)return STORAGE;
    if(n!=40 && n!=42 && n!=47)return FORMAT;
    const bool delta=n==47 && d[42]==WindowManifest::DELTA_PAGES;
    if(delta && win!=&depotPages)return FORMAT;
    // Only the signature names the base of a patch: never accepted without it.
    if(delta && !sessionManifestReady)return REQUIRED;
    WindowManifest saved;uint32_t committed=0;
    const bool idle=win->state==IDLE;
    const bool resume=idle && win->store.load(saved,committed);
    const char* name=storedManifestName();
    if(!sessionManifestReady) {
        if(policy==OTA_SIGNING::Policy::Required)return REQUIRED;
        if(idle && !resume && !clearStoredManifest(name))return STORAGE;
        return labota::OK;
    }
    Status s=verifyWithCurrentKeys(sessionManifest);
    if(s!=labota::OK)return s;
    WindowManifest w;w.size=get32(d);memcpy(w.sha,d+4,32);w.board=get32(d+36);
    if(n==47) {w.coding=d[42];w.imageSize=get32(d+43);}
    if(win==&pages && get32(sessionManifest+4)!=BOARD)return WRONG_BOARD;
    if((s=manifestCovers(sessionManifest,w))!=labota::OK)return s;
    bool stale=false;
    if(delta) {
        uint8_t running[32]{},stored[MANIFEST_BYTES];
        copyRunningImageSha(esp_ota_get_running_partition(),running);
        if(memcmp(running,sessionManifest+44,32))return WRONG_BASE;
        // A patch to another image can no longer be applied: replace it.
        stale=resume && saved.coding==WindowManifest::DELTA_PAGES && loadStoredManifest(name,stored) &&
            memcmp(running,stored+44,32);
        if(stale && !win->store.discard())return STORAGE;
    }
    if(!idle)return labota::OK;
    if(resume && !stale) {
        uint8_t stored[MANIFEST_BYTES];
        return loadStoredManifest(name,stored) && !memcmp(stored,sessionManifest,MANIFEST_BYTES)?labota::OK:MISMATCH;
    }
    return storeManifest(name,sessionManifest)?labota::OK:STORAGE;
}
// Before WINDOW_ACTIVATE of the application slot. Keeps the manifest of
// the candidate for a later REACTIVATE.
Status signedActivation() {
    const auto policy=OTA_SIGNING::policy();
    if(policy==OTA_SIGNING::Policy::Unreadable)return STORAGE;
    uint8_t m[MANIFEST_BYTES];
    const bool have=loadStoredManifest("sman",m);
    // A patch is only ever accepted with its signature, whatever the policy.
    if(policy==OTA_SIGNING::Policy::Required || pages.manifest.coding==WindowManifest::DELTA_PAGES) {
        if(!have)return REQUIRED;
        Status s=verifyWithCurrentKeys(m);
        if(s!=labota::OK)return s;
        if(get32(m+4)!=BOARD)return WRONG_BOARD;
        if((s=manifestCovers(m,pages.manifest))!=labota::OK)return s;
    }
    if(have && get32(m+4)==BOARD && manifestCovers(m,pages.manifest)==labota::OK)
        return storeManifest(candidateManifestName,m)?labota::OK:STORAGE;
    return clearStoredManifest(candidateManifestName)?labota::OK:STORAGE;
}
Status signedReactivation(uint32_t bytes,const uint8_t sha[32]) {
    const auto policy=OTA_SIGNING::policy();
    if(policy==OTA_SIGNING::Policy::Optional)return labota::OK;
    if(policy==OTA_SIGNING::Policy::Unreadable)return STORAGE;
    uint8_t m[MANIFEST_BYTES];
    if(!loadStoredManifest(candidateManifestName,m))return REQUIRED;
    Status s=verifyWithCurrentKeys(m);
    return s!=labota::OK?s:manifestNames(m,BOARD,bytes,sha);
}
ProfileLease profile;
FastProfileRequest proposedFast;
RadioProfile aprsSelectedProfile;
bool aprsProfileSelected=false;

// USB bench bridge. The PC runs the transfer client and this node only
// carries its frames, as the dedicated bridge firmware did. While it is on,
// the node behaves as busy: no beacon, digipeating or APRS-IS from RF.
// WATCH forwards only SERVE_STATUS to USB. Ordinary APRS runs on the
// station's own radio settings and the bridge cannot transmit in this mode.
bool bridgeWatch=false;
bool bridgeOn=false;int bridgeIndex=-1;uint32_t bridgeLast=0;
RadioProfile bridgeProfiles[2]={{434100000,125000,12,5,2},{434500000,500000,7,5,2}};
constexpr uint32_t BRIDGE_IDLE_MS=300000;
bool nodeTransferActive() {
    return armed||pending||profile.mode!=ProfileLease::NORMAL||session.state!=IDLE||pages.state!=IDLE||depotPages.state!=IDLE||RF_ROUTE::busy()||RF_TEST::busy();
}
bool canWatch() {
    auto rx=LoRa_Utils::otaServiceProfile();
    rx.power=bridgeProfiles[0].power; // RX does not depend on TX power
    return rx==bridgeProfiles[0] && !nodeTransferActive() && Config.digi.ecoMode==0;
}
bool bridgeApply(int index) {
    bridgeWatch=false;
    bool ok=!nodeTransferActive() && LoRa_Utils::setBridgeProfile(bridgeProfiles[index]);
    if(ok) {bridgeOn=true;bridgeIndex=index;bridgeLast=millis();}
    else if(bridgeOn) {LoRa_Utils::setOtaFastProfile(false);bridgeOn=false;}
    return ok;
}
void bridgeStop() {
    bridgeWatch=false;
    if(bridgeOn)LoRa_Utils::setOtaFastProfile(false);
    bridgeOn=false;
}
int hexNibble(char c) {
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}
size_t fromHex(const char* text,uint8_t* out,size_t capacity) {
    size_t n=strlen(text);if(n%2 || n/2>capacity)return 0;
    for(size_t i=0;i<n/2;i++) {
        int a=hexNibble(text[2*i]),b=hexNibble(text[2*i+1]);if(a<0||b<0)return 0;
        out[i]=uint8_t(16*a+b);
    }
    return n/2;
}
// The console is a local management interface. Include the callsign in each
// request so a wrong USB port cannot write another station's settings.
void localRadioSettings(const char* input, bool extended) {
    const char* op = extended ? "LOCALRADIO" : "LOCALSF";
    const auto reply = [op](const char* status) { Serial.printf("%s %s\n", op, status); };
    const String expected = Config.callsign + " ";
    const String request(input);
    if (!request.startsWith(expected)) {
        reply("WRONG_STATION");
        return;
    }
#if defined(HAS_SX1276) || defined(HAS_SX1278)
    constexpr int minSf = 7, maxSf = 12; // LoRa APRS uses an explicit header.
#elif defined(HAS_LLCC68)
    constexpr int minSf = 5, maxSf = 11;
#else
    constexpr int minSf = 5, maxSf = 12;
#endif
    const String value = request.substring(expected.length());
    if (rebootAt) {
        reply("RESTARTING");
        return;
    }
    if (value != "?") {
        const auto old = Config.loramodule;
        long long rxFreq = old.rxFreq, txFreq = old.txFreq;
        int rx = 0, tx = 0, rxCr = old.rxCodingRate4, txCr = old.txCodingRate4, consumed = 0;
        const int parsed = extended
            ? sscanf(value.c_str(), "%2d %2d %10lld %10lld %1d %1d%n",
                &rx, &tx, &rxFreq, &txFreq, &rxCr, &txCr, &consumed)
            : sscanf(value.c_str(), "%2d %2d%n", &rx, &tx, &consumed);
        if (parsed != (extended ? 6 : 2) || consumed != int(value.length()) ||
                rx < minSf || rx > maxSf || tx < minSf || tx > maxSf) {
            reply(extended ? "INVALID_PROFILE" : "INVALID_SF");
            return;
        }
        if (extended && (rxFreq < 137000000 || rxFreq > 1020000000 ||
                txFreq < 137000000 || txFreq > 1020000000 ||
                rxCr < 5 || rxCr > 8 || txCr < 5 || txCr > 8 ||
                !LoRa_Utils::otaProfileSupported({uint32_t(rxFreq), uint32_t(old.rxSignalBandwidth), uint8_t(rx), uint8_t(rxCr), 2}) ||
                !LoRa_Utils::otaProfileSupported({uint32_t(txFreq), uint32_t(old.txSignalBandwidth), uint8_t(tx), uint8_t(txCr), 2}))) {
            reply("INVALID_PROFILE");
            return;
        }
        if (bridgeOn || bridgeWatch || nodeTransferActive() || isUpdatingOTA ||
                REMOTE_CONFIG::linkStaged() || REMOTE_CONFIG::linkConfirmationPending()) {
            reply("BUSY");
            return;
        }
        if (rx != old.rxSpreadingFactor || tx != old.txSpreadingFactor ||
                rxFreq != old.rxFreq || txFreq != old.txFreq ||
                rxCr != old.rxCodingRate4 || txCr != old.txCodingRate4) {
            auto& radio = Config.loramodule;
            radio.rxSpreadingFactor = rx;
            radio.txSpreadingFactor = tx;
            radio.rxFreq = long(rxFreq);
            radio.txFreq = long(txFreq);
            radio.rxCodingRate4 = rxCr;
            radio.txCodingRate4 = txCr;
            if (!Config.writeFile()) {
                radio = old;
                reply("SAVE_FAILED");
                return;
            }
            rebootAt = millis() + 400;
            reply("RESTARTING");
            return;
        }
    }
    const auto& radio = Config.loramodule;
    if (extended) {
        Serial.printf("%s %s %d %d %d %d %ld %ld %d %d\n", op, Config.callsign.c_str(),
            radio.rxSpreadingFactor, radio.txSpreadingFactor, minSf, maxSf,
            radio.rxFreq, radio.txFreq, radio.rxCodingRate4, radio.txCodingRate4);
    } else {
        Serial.printf("%s %s %d %d %d %d\n", op, Config.callsign.c_str(),
            radio.rxSpreadingFactor, radio.txSpreadingFactor, minSf, maxSf);
    }
}

bool bridgeCommand(const char* line) {
    if (!strncmp(line, "LOCALRADIO ", 11)) {
        localRadioSettings(line + 11, true);
        return true;
    }
    if (!strncmp(line, "LOCALSF ", 8)) {
        localRadioSettings(line + 8, false);
        return true;
    }
    if(!strncmp(line,"OTABRIDGE ",10)) {
        long baud=strtol(line+10,nullptr,10);
        bool ok=baud==115200||baud==230400||baud==460800||baud==921600;
        Serial.printf("OTABRIDGE %s\n",ok?"OK":"ERROR");
#if ARDUINO_USB_CDC_ON_BOOT
        // Native USB console: the line speed does not apply.
#else
        if(ok) {Serial.flush();Serial.updateBaudRate(baud);}
#endif
    } else if(!strcmp(line,"BRIDGE WATCH?")) {
        Serial.println(canWatch()?"BRIDGE WATCH AVAILABLE":"BRIDGE WATCH UNAVAILABLE");
    } else if(!strcmp(line,"BRIDGE WATCH ROUTE?")) {
        Serial.println(canWatch()?"BRIDGE WATCH ROUTE AVAILABLE":"BRIDGE WATCH ROUTE UNAVAILABLE");
    } else if(!strcmp(line,"BRIDGE WATCH")) {
        if(canWatch() && (bridgeWatch || (bridgeOn && LoRa_Utils::setOtaFastProfile(false)))) {
            bridgeOn=false;bridgeIndex=-1;bridgeWatch=true;bridgeLast=millis();
            Serial.println("BRIDGE WATCH OK");
        } else Serial.println("BRIDGE WATCH ERROR");
    } else if(!strcmp(line,"BRIDGE OFF")) {
        bridgeStop();bridgeIndex=-1;Serial.println("BRIDGE OFF OK");
    } else if(!strcmp(line,"RADIOSERVICE")) {
        const auto p=LoRa_Utils::otaServiceProfile();
        Serial.printf("RADIOSERVICE %lu %lu %u %u %d\n",(unsigned long)p.frequencyHz,
            (unsigned long)p.bandwidthHz,p.sf,p.cr,p.power);
    } else if(!strcmp(line,"RADIOPROFILE")) {
        labota::RadioProfile p;
        if(LoRa_Utils::readOtaProfile(p))Serial.printf("RADIOPROFILE %lu %lu %u %u %d\n",
            (unsigned long)p.frequencyHz,(unsigned long)p.bandwidthHz,p.sf,p.cr,p.power);
        else Serial.println("RADIOPROFILE UNKNOWN");
    } else if(!strncmp(line,"PROFILEDEF ",11)) {
        const char* cursor=line+11;long long values[6]{};bool ok=true;
        for(int i=0;i<6 && ok;i++) {
            errno=0;char* end;values[i]=strtoll(cursor,&end,10);
            ok=errno!=ERANGE && end!=cursor && (*end==' '||*end==0);cursor=end;
        }
        while(*cursor==' ')++cursor;
        ok=ok && !*cursor && values[0]>=0 && values[0]<=1 && values[1]>0 && values[1]<=UINT32_MAX &&
            values[2]>0 && values[2]<=UINT32_MAX && values[3]>=0 && values[3]<=255 &&
            values[4]>=0 && values[4]<=255 && values[5]>=-128 && values[5]<=127;
        if(ok) {
            RadioProfile p{uint32_t(values[1]),uint32_t(values[2]),uint8_t(values[3]),uint8_t(values[4]),int8_t(values[5])};
            ok=LoRa_Utils::otaProfileSupported(p);
            if(ok)bridgeProfiles[values[0]]=p;
        }
        Serial.printf("PROFILEDEF %lld %s\n",values[0],ok?"OK":"ERROR");
    } else if(!strcmp(line,"PROFILE 0") || !strcmp(line,"PROFILE 1")) {
        int index=line[8]=='1';
        Serial.printf("PROFILE %d %s\n",index,bridgeApply(index)?"OK":"ERROR");
    } else if(!strncmp(line,"TX ",3) || !strncmp(line,"TXRAW ",6)) {
        bool raw=line[2]=='R';uint8_t frame[255];size_t n=fromHex(line+(raw?6:3),frame,sizeof frame);
        // Same frame types as the dedicated bridge: bench OTA frames, or APRS frames for TXRAW.
        bool valid=raw ? n>=3 && frame[0]==0x3c && frame[1]==0xff && (frame[2]==1||frame[2]==2||frame[2]==0x81) :
            (n>=51 && !memcmp(frame,"\x3c\xff\x7e",3) && (frame[3]==1||frame[3]==2)) ||
            (n>=80 && !memcmp(frame,"\x3c\xff\x7d\x01",4));
        if(!valid) {Serial.println("ERROR frame");return true;}
        if(!bridgeOn && bridgeIndex>=0)bridgeApply(bridgeIndex);
        if(!bridgeOn) {Serial.println("ERROR bridge");return true;}
        bridgeLast=millis();
        Serial.printf("TXDONE %d\n",LoRa_Utils::sendOtaFrame(frame,n,false)?0:-1);
    } else return false;
    return true;
}

bool equalTag(const uint8_t* f,size_t n) {
    uint8_t digest[32];if(!REMOTE_AUTH::otaTag(f,n-16,digest))return false;
    uint8_t difference=0;for(int i=0;i<16;i++)difference|=digest[i]^f[n-16+i];
    return difference==0;
}
bool address(const uint8_t* bytes,const String& value) {
    if(value.isEmpty()||value.length()>8)return false;
    uint8_t padded[8]{};memcpy(padded,value.c_str(),value.length());
    return !memcmp(bytes,padded,8);
}
bool runningManifest(uint8_t sha[32],uint32_t& bytes) {
    Preferences p;if(!p.begin("rf-ota",true))return false;
    bool ok=p.getUInt("candidate",0)==esp_ota_get_running_partition()->address &&
        p.getBytes("sha",sha,32)==32;
    bytes=p.getUInt("size",0);p.end();return ok && bytes;
}

// USB and web installs can replace the app at the same address as an old
// radio candidate. Only CONFIRM should rely on that candidate's manifest.
// Returns the length of the running image, 0 if it could not be read.
uint32_t copyRunningImageSha(const esp_partition_t* running, uint8_t* out) {
    // The running image changes only on reboot. Cache successful reads in RAM.
    static uint8_t digest[32];
    static bool valid = false;
    static uint32_t length = 0;
    if (!valid) {
        const esp_partition_pos_t position{running->address, running->size};
        esp_image_metadata_t metadata{};
        metadata.start_addr = running->address;
        // Graywolf hashes the whole firmware.bin, including the ESP image's
        // appended digest, but excluding unused space in the partition.
        valid = esp_image_verify(ESP_IMAGE_VERIFY, &position, &metadata) == ESP_OK &&
                metadata.image_len > 0 &&
                hashPartition(running, metadata.image_len, digest);
        length = metadata.image_len;
    }
    if (valid) memcpy(out, digest, sizeof digest);
    else memset(out, 0, sizeof digest); // Unknown image, retry on the next reply.
    return valid ? length : 0;
}

bool radioStateReply(const uint8_t* request,Status result) {
    uint8_t f[88]{};memcpy(f,"\x3c\xff\x7e\x02",4);f[4]=128;
    memcpy(f+5,request+5,12);f[18]=37;
    memcpy(f+19,Config.callsign.c_str(),Config.callsign.length());memcpy(f+27,request+19,8);
    f[35]=request[4];f[36]=result;
    RadioProfile effective(0,0,0,0,0);bool known=LoRa_Utils::readOtaProfile(effective);
    encodeCoordinationState(f+41,rendezvous.phase,armed,RF_ROUTE::busy(),known,
        LoRa_Utils::otaServiceProfile(),effective,rendezvous.sequence);
    uint8_t digest[32];if(!REMOTE_AUTH::otaTag(f,72,digest))return false;
    memcpy(f+72,digest,16);return LoRa_Utils::sendOtaFrame(f,sizeof f);
}
bool sendServeStatus(const uint8_t* recipient,uint32_t offset,Status result,bool report) {
    uint8_t frame[71]{};
    memcpy(frame,"\x3c\xff\x7e\x02",4);frame[4]=ACK;
    memcpy(frame+5,nonce,8);put32(frame+13,offset);frame[18]=20;
    memcpy(frame+19,Config.callsign.c_str(),std::min(size_t(8),size_t(Config.callsign.length())));
    memcpy(frame+27,recipient,8);frame[35]=SERVE_STATUS;frame[36]=result;
    put32(frame+37,session.written);
    frame[41]=server.state;frame[42]=server.failure;put32(frame+43,server.position);
    put32(frame+47,server.total);put32(frame+51,server.repairs);
    uint8_t digest[32];
    if(REMOTE_AUTH::otaTag(frame,55,digest)) {
        memcpy(frame+55,digest,16);
        return LoRa_Utils::sendOtaFrame(frame,sizeof frame,report);
    }
    return false;
}
bool sendReport() {
    const bool relayed=RF_ROUTE::behindRelays();
    if(relayed)RF_ROUTE::sendUpstream(true);
    const bool sent=sendServeStatus(peer,++reports.sequence,labota::OK,true);
    if(relayed)RF_ROUTE::sendUpstream(false);
    return sent;
}
void traceHello(const uint8_t* request,const char* event) {
    if(request[4]==HELLO)
        Serial.printf("[RFOTA] HELLO offset=%lu %s\n",(unsigned long)get32(request+13),event);
}

uint32_t staleCounter=0; // highest HELLO counter, for the answer to an older one
void reply(const uint8_t* request,Status result) {
    uint8_t frame[160]{};memcpy(frame,"\x3c\xff\x7e\x02",4);frame[4]=ACK;
    memcpy(frame+5,nonce,8);memcpy(frame+13,request+13,4);
    memcpy(frame+19,Config.callsign.c_str(),Config.callsign.length());memcpy(frame+27,request+19,8);
    bool windowOp=request[4]>=WINDOW_START && request[4]<=WINDOW_ACTIVATE;
#ifdef RFOTA_DIAGNOSTICS
    windowOp=windowOp || request[4]==24 || request[4]==26;
#endif
    frame[35]=request[4];frame[36]=result;put32(frame+37,windowOp?win->written:session.written);
    if(request[4]==HELLO && result==COUNTER)put32(frame+37,staleCounter);
#ifdef RFOTA_DIAGNOSTICS
    if(request[4]==24) {
        frame[41]=pageStorage.cutPaused?1:0;put32(frame+42,pageStorage.cutOffset);
        frame[46]=uint8_t(pageStorage.cutBytes>>8);frame[47]=uint8_t(pageStorage.cutBytes);
        frame[18]=13;uint8_t digest[32];
        if(REMOTE_AUTH::otaTag(frame,48,digest)) {
            memcpy(frame+48,digest,16);LoRa_Utils::sendOtaFrame(frame,64);
        }
        return;
    }
#endif
    if(request[4]==WINDOW_START || request[4]==WINDOW_QUERY) {
        unsigned width=win->geometry.bitmapBytes();
        win->bitmap(get32(request+13)).encode(frame+41,width);frame[18]=6+width;uint8_t digest[32];
        if(REMOTE_AUTH::otaTag(frame,41+width,digest)) {
            memcpy(frame+41+width,digest,16);LoRa_Utils::sendOtaFrame(frame,57+width);
        }
        return;
    }
    if(request[4]==25) {
        auto stats=LoRa_Utils::otaTxStats();put32(frame+41,statsBootId);
        put32(frame+45,stats.frames);put32(frame+49,stats.errors);put32(frame+53,stats.bytes);
        put32(frame+57,uint32_t(stats.airtimeUs>>32));put32(frame+61,uint32_t(stats.airtimeUs));
        esp_app_desc_t description{};
        esp_ota_get_partition_description(esp_ota_get_running_partition(),&description);
        memcpy(frame+65,description.app_elf_sha256,32);frame[18]=62;uint8_t digest[32];
        if(REMOTE_AUTH::otaTag(frame,97,digest)) {memcpy(frame+97,digest,16);LoRa_Utils::sendOtaFrame(frame,113);}
        return;
    }
    if(request[4]==DEPOT_STATUS) {
        frame[41]=depotIo.available?1:0;DepotIndex index;
        if(!depotIo.available || !depotIo.loadIndex(index))index={};
        // Offset 1 asks for the container sizes too.
        const size_t bytes=get32(request+13)==1?DepotIndex::EXTENDED_BYTES:DepotIndex::BYTES;
        index.encodeExtended(frame+42);frame[18]=uint8_t(7+bytes);uint8_t digest[32];
        const size_t n=42+bytes;
        if(REMOTE_AUTH::otaTag(frame,n,digest)) {memcpy(frame+n,digest,16);LoRa_Utils::sendOtaFrame(frame,n+16);}
        return;
    }
    if(request[4]==DELTA_STATUS) {
        frame[41]=DELTA_VERSION;put32(frame+42,depotIo.patchBytes(0));frame[18]=11;uint8_t digest[32];
        if(REMOTE_AUTH::otaTag(frame,46,digest)) {memcpy(frame+46,digest,16);LoRa_Utils::sendOtaFrame(frame,62);}
        return;
    }
    if(request[4]==DELTA_APPLY) {
        frame[41]=deltaApply.state;put32(frame+42,deltaApply.progress());frame[18]=11;uint8_t digest[32];
        if(REMOTE_AUTH::otaTag(frame,46,digest)) {memcpy(frame+46,digest,16);LoRa_Utils::sendOtaFrame(frame,62);}
        return;
    }
    if(request[4]==SERVE_STATUS) {
        sendServeStatus(request+19,get32(request+13),result,false);
        return;
    }
    if(request[4]==NETWORK_STATUS) {
        frame[41]=uint8_t(WiFi.getMode());frame[42]=networkManager->isConnected()?1:0;
        frame[43]=networkManager->hasActiveInterface()?1:0;frame[18]=9;
        uint8_t digest[32];
        if(REMOTE_AUTH::otaTag(frame,44,digest)) {
            memcpy(frame+44,digest,16);LoRa_Utils::sendOtaFrame(frame,60);
        }
        return;
    }
    if(request[4]==DATA) {
        frame[18]=6;uint8_t digest[32];
        if(REMOTE_AUTH::otaTag(frame,41,digest)) {
            memcpy(frame+41,digest,16);LoRa_Utils::sendOtaFrame(frame,57);
        }
        return;
    }
    if(request[4]==GET_STATUS && get32(request+13)==SERVE_REPORTS_V1 && result==labota::OK)
        put32(frame+37,SERVE_REPORTS_V1);
#ifdef ENABLE_RF_ROUTE
    if(request[4]==GET_STATUS && get32(request+13)==labota::SERVE_RELAY_V1 && result==labota::OK)
        put32(frame+37,labota::SERVE_RELAY_V1);
#endif
    if(request[4]==GET_STATUS && get32(request+13)==SIGNED_MANIFEST_V1 && result==labota::OK)
        put32(frame+37,SIGNED_MANIFEST_V1);
    frame[41]=pending?1:0;
    const esp_partition_t* running = esp_ota_get_running_partition();
    put32(frame+42,running->address);
    put32(frame+46,esp_ota_get_boot_partition()->address);
    size_t vl=std::min(size_t(versionNumber.length()),size_t(40));frame[50]=uint8_t(vl);
    memcpy(frame+51,versionNumber.c_str(),vl);
    copyRunningImageSha(running, frame + 51 + vl);
    size_t len=51+vl+32;size_t body=len-35;frame[17]=uint8_t(body>>8);frame[18]=uint8_t(body);
    uint8_t digest[32];
    if(!REMOTE_AUTH::otaTag(frame,len,digest)) {
        traceHello(request,"error:reply-auth");
        return;
    }
    memcpy(frame+len,digest,16);
    bool sent=LoRa_Utils::sendOtaFrame(frame,len+16);
    if(request[4]==HELLO)
        Serial.printf("[RFOTA] HELLO offset=%lu status=%u reply=%s\n",
            (unsigned long)get32(request+13),unsigned(result),sent?"sent":"failed");
}
void cancel() {
    reports={};
    session.cancel();armed=false;memset(nonce,0,8);serveSource.clear();groupTransfer.clear();server.stop();
    sessionManifestReady=false;deltaApply.stop();
    pages.suspend(); // retain the durable checkpoint for a fresh authenticated session
    depotPages.suspend();win=&pages;
    if(profile.mode!=ProfileLease::NORMAL)LoRa_Utils::setOtaFastProfile(false);
    profile.reset();
}
void rollback() {
    Serial.println("[RFOTA] Unconfirmed application: rollback");Serial.flush();
    esp_ota_mark_app_invalid_rollback_and_reboot();
    // If no rollback slot is available, reset rather than silently confirm.
    ESP.restart();
}
// Native USB console (ESP32-S3 USB Serial/JTAG, e.g. QRP Labs): in the
// Arduino core we build with, a reply written while the driver briefly
// believes the host is gone is parked in its buffer with no send scheduled,
// and leaves only with the next write (seen as TXDONE arriving with the
// answer to the next bridge command). Re-arm the send interrupt so parked
// bytes go out; same step as the upstream fix (arduino-esp32 #12606).
// Serial.flush() would not help: in that state it discards the buffer.
static void kickUsbTx() {
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
    usb_serial_jtag_ll_ena_intr_mask(USB_SERIAL_JTAG_INTR_SERIAL_IN_EMPTY);
#endif
}
// OTASIGNKEY <1|2> <key id> <public key> installs a key; OTASIGNKEY <1|2> CLEAR removes it.
void signingKeyCommand(char* a) {
    if((a[0]!='1' && a[0]!='2') || a[1]!=' ') {
        Serial.println("OTASIGNKEY_ERROR usage: OTASIGNKEY <1|2> <key id> <public key> | OTASIGNKEY <1|2> CLEAR");return;
    }
    const unsigned slot=unsigned(a[0]-'1');
    char* rest=a+2;
    if(!strcmp(rest,"CLEAR")) {Serial.println(OTA_SIGNING::clearKey(slot)?"OTASIGNKEY_CLEARED":"OTASIGNKEY_ERROR could not clear the key");return;}
    char* end=nullptr;long id=strtol(rest,&end,10);
    if(end==rest || *end!=' ' || id<1 || id>255) {Serial.println("OTASIGNKEY_ERROR key id must be 1-255");return;}
    const char* error=OTA_SIGNING::setKey(slot,uint8_t(id),String(end+1));
    if(error)Serial.printf("OTASIGNKEY_ERROR %s\n",error);
    else Serial.printf("OTASIGNKEY_SAVED %u %s\n",unsigned(id),OTA_SIGNING::fingerprint(slot).c_str());
}
void printSigningState() {
    const auto policy=OTA_SIGNING::policy();
    Serial.printf("OTASIGN policy=%s",policy==OTA_SIGNING::Policy::Required?"required":
        policy==OTA_SIGNING::Policy::Optional?"optional":"unreadable");
    for(unsigned slot=0;slot<SIGNING_KEY_SLOTS;++slot) {
        const auto state=OTA_SIGNING::slotState(slot);
        if(state==OTA_SIGNING::Slot::Installed)
            Serial.printf(" key%u=%u:%s",slot+1,unsigned(OTA_SIGNING::keyId(slot)),OTA_SIGNING::fingerprint(slot).c_str());
        else Serial.printf(" key%u=%s",slot+1,state==OTA_SIGNING::Slot::Unreadable?"unreadable":"none");
    }
    Serial.println();
}
void serialCommands() {
    static uint32_t lastLineAt=0;
    // Native USB returns -1 after Serial.end(), including in eco mode.
    while(Serial.available() > 0) {
        char c=char(Serial.read());
        if(c=='\n') {
            serialInput[serialLength]=0;
            if(serialOverflow) {} // an over-long line is dropped whole, never executed truncated
            else if(bridgeCommand(serialInput)) {}
#ifdef RFOTA_DIAGNOSTICS
            else if(!strncmp(serialInput,"OTAPROVISION ",13)) {
                char* key=strchr(serialInput+13,' ');
                if(key) {
                    *key++=0;
                    if(REMOTE_AUTH::setSecret(String(key))) {
                        Config.remoteManagement.authController=serialInput+13;
                        Serial.println(Config.writeFile()?"OTAPROVISIONED":"OTAPROVISION_ERROR");
                    }
                }
            } else if(!strcmp(serialInput,"OTATESTPROFILE")) {
                Config.loramodule.rxFreq=Config.loramodule.txFreq=434500000;
                Config.loramodule.rxSignalBandwidth=Config.loramodule.txSignalBandwidth=500000;
                Config.loramodule.rxSpreadingFactor=Config.loramodule.txSpreadingFactor=7;
                Config.loramodule.rxCodingRate4=Config.loramodule.txCodingRate4=5;
                Config.loramodule.power=2;Config.digi.ecoMode=0;
                Serial.println(Config.writeFile()?"OTAPROFILE_SAVED":"OTAPROFILE_ERROR");
            } else if(!strcmp(serialInput,"OTABASEPROFILE")) {
                Config.loramodule.rxFreq=Config.loramodule.txFreq=434100000;
                Config.loramodule.rxSignalBandwidth=Config.loramodule.txSignalBandwidth=125000;
                Config.loramodule.rxSpreadingFactor=Config.loramodule.txSpreadingFactor=12;
                Config.loramodule.rxCodingRate4=Config.loramodule.txCodingRate4=5;
                Config.loramodule.power=2;Config.digi.ecoMode=0;
                Serial.println(Config.writeFile()?"OTABASE_SAVED":"OTABASE_ERROR");
            } else if(!strcmp(serialInput,"OTAOFFLINE")) {
                Config.wifiAPs.clear();Config.wifiAutoAP.enabled=false;
                bool saved=Config.writeFile();
                networkManager->disconnectWiFi();networkManager->disableAP();
                Serial.println(saved?"OTAOFFLINE_SAVED":"OTAOFFLINE_ERROR");
            } else if(!strncmp(serialInput,"OTAROUTE ",9)) {
                char* encoded=strchr(serialInput+9,' ');
                if(encoded) {*encoded++=0;Serial.println(RF_ROUTE::configureTarget(Config.remoteManagement.authController.c_str(),serialInput+9,encoded)?"OTAROUTE_SAVED":"OTAROUTE_ERROR");}
            } else if(!strcmp(serialInput,"OTARESET")) {
                Serial.flush();ESP.restart();
            } else if(!strcmp(serialInput,"OTASIGNCORRUPT POLICY") || !strcmp(serialInput,"OTASIGNCORRUPT KEY")) {
                Serial.println(OTA_SIGNING::corruptForTest(serialInput[15]=='P')?"OTASIGNCORRUPT_DONE":"OTASIGNCORRUPT_ERROR");
            }
#endif
            // Operator signing keys and policy: local console only.
            else if(!strncmp(serialInput,"OTASIGNKEY ",11))signingKeyCommand(serialInput+11);
            else if(!strcmp(serialInput,"OTASIGNREQUIRE ON") || !strcmp(serialInput,"OTASIGNREQUIRE OFF")) {
                const bool on=serialInput[16]=='N';
                Serial.println(OTA_SIGNING::setRequired(on)?(on?"OTASIGNREQUIRE_SAVED ON":"OTASIGNREQUIRE_SAVED OFF"):"OTASIGNREQUIRE_ERROR");
            }
            else if(!strcmp(serialInput,"OTASIGN?"))printSigningState();
            serialLength=0;serialOverflow=false;memset(serialInput,0,sizeof serialInput);
            lastLineAt=millis();kickUsbTx();
        } else if(c!='\r') {
            if(serialLength+1<sizeof serialInput)serialInput[serialLength++]=c;
            else serialOverflow=true;
        }
    }
    // Keep re-arming while bridging (frames received over the air are also
    // reported on USB) and shortly after a command, until any parked reply
    // has left.
    if(bridgeOn || bridgeWatch || (lastLineAt && millis()-lastLineAt<200)) kickUsbTx();
}
}
namespace RF_OTA {
void earlyBoot() {
    esp_ota_img_states_t state;
    pending=esp_ota_get_state_partition(esp_ota_get_running_partition(),&state)==ESP_OK && state==ESP_OTA_IMG_PENDING_VERIFY;
    bootAt=millis();confirmWindow.begin(bootAt);
    // Read and clear the radio activation mark on every boot, so that a
    // stale mark never applies to a later image.
    bool radioActivated=false;
    {
        Preferences p;
        if(p.begin("rf-ota",false)) {
            radioActivated=p.getBool("rf-activated",false);
            if(radioActivated)p.remove("rf-activated");
            p.end();
        }
    }
    if(pending && !radioActivated) {
        if(esp_ota_mark_app_valid_cancel_rollback()==ESP_OK) {
            pending=false;Serial.println("[RFOTA] Locally installed application validated");
        } else Serial.println("[RFOTA] Local application could not be validated");
    }
    if(pending) {
        // A crash/hang before the main loop must also reach the bootloader.
        esp_task_wdt_init(60,true);watchdog=esp_task_wdt_add(nullptr)==ESP_OK;
        Serial.println("[RFOTA] Pending radio confirmation");
        Preferences p;
        if(p.begin("rf-ota",false)) {
            bool fail=p.getBool("fail-once",false);
            if(fail) p.remove("fail-once");
            p.end();
            if(fail) {Serial.println("[RFOTA] Injected unconfirmed-boot failure");Serial.flush();delay(3000);ESP.restart();}
        }
    }
}
void begin() {
    radioReady=true;statsBootId=esp_random();
    // Hash the running image now: a HELLO answered seconds late can find a relay
    // already receiving another station.
    uint8_t digest[32];copyRunningImageSha(esp_ota_get_running_partition(),digest);
    if(!depotIo.begin())Serial.println("[RFOTA] Unknown flash layout, depot disabled");
    Serial.printf("[RFOTA] Ready version=%s running=%s pending=%u board=%.4s\n",versionNumber.c_str(),esp_ota_get_running_partition()->label,unsigned(pending.load()),boardMarker+20);
}
bool awaitingConfirmation() {return pending;}
bool busy() {return armed||pending||profile.mode!=ProfileLease::NORMAL||bridgeOn||rendezvous.phase!=Rendezvous::SERVICE;}
bool forwardRendezvousControl(const String& input) {
    if(rendezvous.phase!=Rendezvous::CONTROL || RF_ROUTE::busy())return false;
    const String local=Config.tacticalCallsign.isEmpty()?Config.callsign:Config.tacticalCallsign;
    std::string wire;
    if(!labota::rendezvousControl(input.c_str(),Config.remoteManagement.authController.c_str(),
            rendezvousRecipient,local.c_str(),wire))return false;
    return LoRa_Utils::sendOtaFrame(reinterpret_cast<const uint8_t*>(wire.data()),wire.size(),true);
}
bool bridgeActive() {return bridgeOn || bridgeWatch;}
bool bridgeFrame(const uint8_t* f,size_t n,float rssi,float snr,float fo) {
    const bool report=(n==71 && !memcmp(f,"\x3c\xff\x7e\x02\x80",5) && f[35]==SERVE_STATUS) ||
        // The same report brought by a relay.
        (n==100 && !memcmp(f,"\x3c\xff\x7d\x01\x03",5) && f[17]==ACK && f[48]==SERVE_STATUS);
    if(!bridgeOn && !(bridgeWatch && report))return false;
    static char text[3+2*255+1];
    memcpy(text,"RX ",3);size_t count=n<255?n:255;
    for(size_t i=0;i<count;i++)snprintf(text+3+2*i,3,"%02x",f[i]);
    text[3+2*count]=0;
    Serial.printf("RXMETA rssi=%.2f snr=%.2f fo=%.0f\n",rssi,snr,fo);Serial.println(text);
    // Bench frames stop here; other traffic continues to the APRS handlers.
    return n>=3 && f[0]==0x3c && f[1]==0xff && (f[2]==0x7e||f[2]==0x7d);
}

// Sends one APRS message line to the controller, waiting for a free channel
// rather than dropping the only application reply.
bool sendControlText(const String& controller,const String& local,const String& text) {
    String to=controller;while(to.length()<9)to+=' ';
    String response=STATION_Utils::localReplyHeader(local,controller,false)+"::"+to+":"+text;
    String wire=String("\x3c\xff\x01")+response;
    if(wire.length()>255)return false;
    const uint32_t started=millis();
    for(unsigned attempt=1;;++attempt) {
        if(LoRa_Utils::sendOtaFrame(reinterpret_cast<const uint8_t*>(wire.c_str()),wire.length(),true)) {
            Serial.printf("[RFOTA] Reply sent to %s attempt=%u after=%lums tx=%lu power=%d \"%s\"\n",controller.c_str(),
                attempt,(unsigned long)(millis()-started),(unsigned long)Config.loramodule.txFreq,Config.loramodule.power,text.c_str());
            return true;
        }
        if(uint32_t(millis()-started)>=12000U) {
            Serial.printf("[RFOTA] Reply NOT sent to %s after %u attempts \"%s\"\n",controller.c_str(),attempt,text.c_str());
            return false;
        }
        if(watchdog)esp_task_wdt_reset();
        delay(200+random(0,200));
    }
}
// A command heard directly while a relay named in its path has still to
// repeat it is answered after that repeat, never during it: both stations
// would start at once and collide at the controller. The answer waits for the
// repeated copy, or for a deadline if this node does not hear the relay.
struct PendingReply {
    bool active=false,switchFast=false,returnNormal=false;
    bool paused=false; // acknowledged; the relays of the return path repeat that first
    uint16_t lease=0;uint32_t deadline=0;
    String controller,local,ackId,answer,envelope;
} pendingReply;
uint32_t pauseAfterAck(const String& controller,const String& local,const String& ackId) {
    const String header=STATION_Utils::localReplyHeader(local,controller,false);
    return REPLY_PAUSE::afterAck(std::string(header.c_str()),
        LoRa_Utils::otaTimeOnAirMs(3+header.length()+12+3+ackId.length()));
}
void flushPendingReply(const char* why) {
    if(!pendingReply.active)return;
    PendingReply r=pendingReply;pendingReply.active=false;
    Serial.printf("[RFOTA] Deferred reply released: %s\n",why);
    if(r.ackId.length()) {
        sendControlText(r.controller,r.local,"ack"+r.ackId);
        const uint32_t pause=pauseAfterAck(r.controller,r.local,r.ackId);
        if(pause && strcmp(why,"newer command")) {
            pendingReply=r;pendingReply.active=pendingReply.paused=true;pendingReply.ackId="";
            pendingReply.deadline=millis()+pause;return;
        }
    }
    bool sent=sendControlText(r.controller,r.local,r.answer);
    if(sent && r.switchFast)profile.prepare(millis(),r.lease);
    if(sent && r.returnNormal)cancel();
}
// Sends an answer whose command has been acknowledged, after the pause.
void deferAnswer(const String& controller,const String& local,const String& answer,const String& envelope,
        uint32_t pause,bool switchFast=false,uint16_t lease=0,bool returnNormal=false) {
    pendingReply={};
    pendingReply.active=pendingReply.paused=true;pendingReply.switchFast=switchFast;pendingReply.returnNormal=returnNormal;
    pendingReply.lease=lease;pendingReply.deadline=millis()+pause;
    pendingReply.controller=controller;pendingReply.local=local;pendingReply.answer=answer;pendingReply.envelope=envelope;
    if(!pause)flushPendingReply("no relay");
}
bool handleAprsControl(const String& packet) {
    // Only direct RF APRS messages, addressed to this node, from the configured
    // controller. Other traffic is left to the ordinary APRS handlers.
    int gt=packet.indexOf('>'), info=packet.indexOf(':');
    if(gt<1 || info<gt || packet.length()<unsigned(info+12) ||
       packet[info+1]!=':' || packet[info+11]!=':')return false;
    String target=packet.substring(info+2,info+11);target.trim();
    String local=Config.tacticalCallsign.isEmpty()?Config.callsign:Config.tacticalCallsign;
    if(target!=local)return false;
    String envelope=packet.substring(info+12);
    int brace=envelope.indexOf('{');String messageId;
    if(brace>=0) {
        messageId=envelope.substring(brace+1);envelope=envelope.substring(0,brace);
        int suffix=messageId.indexOf('}');if(suffix>=0)messageId=messageId.substring(0,suffix);
        if(messageId.length()>5)messageId="";
        for(unsigned i=0;i<messageId.length();++i)
            if(!((messageId[i]>='0'&&messageId[i]<='9')||
                 (messageId[i]>='A'&&messageId[i]<='Z')||
                 (messageId[i]>='a'&&messageId[i]<='z'))) {messageId="";break;}
    }
    if(!envelope.startsWith("!RC1:"))return false;
    int start=5;
    for(int i=0;i<2;++i) {start=envelope.indexOf(':',start);if(start<0)return false;++start;}
    if(!envelope.substring(start).startsWith("OTA="))return false;
    String controller=packet.substring(0,gt);
    if(controller!=Config.remoteManagement.authController || !Config.loramodule.txActive ||
       Config.digi.ecoMode!=0 || isUpdatingOTA)return true;
    const bool relayExpected=AprsOtaCommand::awaitsRelay(std::string(packet.substring(gt+1,info).c_str()));
    auto auth=REMOTE_AUTH::verifyAndConsume(envelope,controller,
        Config.remoteManagement.authController,Config.callsign);
    auto sendText=[&](const String& text) {return sendControlText(controller,local,text);};
    if(auth.status!=REMOTE_AUTH::Status::Accepted && auth.status!=REMOTE_AUTH::Status::Replay) {
        sendText("AUTH FAILED");return true;
    }
    STATION_Utils::learnReturnPath(controller,packet);
    if(auth.status==REMOTE_AUTH::Status::Replay) {
        // The relay's copy of a command answered later: the channel is free now.
        if(pendingReply.active && pendingReply.envelope==envelope && !relayExpected) {
            if(!pendingReply.paused)flushPendingReply("relay repeat heard");
            return true;
        }
        if(!messageId.isEmpty())sendText("ack"+messageId);
        // Older than the replay window: not executed; the controller lost
        // its counter (see QUERY_Utils).
        if(auth.counter+64<=REMOTE_AUTH::acceptedCounter()) {
            String answer=REMOTE_AUTH::counterAnswer(controller,Config.callsign,REMOTE_AUTH::base36(auth.counter));
            if(!answer.isEmpty())sendText(answer);
        } else {
            // Repeated because its answer did not arrive: send that again.
            const String answer=recentControl.repeat(auth.counter,millis()).c_str();
            if(!answer.isEmpty())deferAnswer(controller,local,answer,envelope,
                messageId.isEmpty()?0:pauseAfterAck(controller,local,messageId));
        }
        return true;
    }
    flushPendingReply("newer command");
    if(!messageId.isEmpty() && !relayExpected)sendText("ack"+messageId);
    AprsOtaCommand command;String answer;
    bool switchFast=false,returnNormal=false;
    if(!AprsOtaCommand::parse(std::string(auth.command.c_str()),command))answer="OTA BAD COMMAND";
    else if(command.kind==AprsOtaCommand::STATUS) {
        answer="OTA "+String(profile.mode==ProfileLease::FAST?"FAST":"NORMAL")+
            " ARMED="+String(armed?1:0)+" PROFILE="+String(aprsProfileSelected?1:0);
        if(aprsProfileSelected)answer+=" "+String(aprsSelectedProfile.frequencyHz)+","+
            String(aprsSelectedProfile.bandwidthHz)+","+String(aprsSelectedProfile.sf)+","+
            String(aprsSelectedProfile.cr)+","+String(aprsSelectedProfile.power);
    } else if(command.kind==AprsOtaCommand::ROUTE_STATUS) {
        char text[64];RF_ROUTE::describeRoute(text,sizeof text);answer="OTA "+String(text);
    } else if(pending || RF_ROUTE::busy())answer="OTA BUSY";
    else if(command.kind==AprsOtaCommand::NORMAL) {
        answer="OTA RETURN NORMAL";returnNormal=true;
    } else if(armed || profile.mode!=ProfileLease::NORMAL || session.state!=IDLE || pages.state!=IDLE || depotPages.state!=IDLE)
        answer="OTA BUSY";
    else if(command.kind==AprsOtaCommand::RELAY || command.kind==AprsOtaCommand::VIA ||
            command.kind==AprsOtaCommand::ROUTE_OFF) {
        // The route controller is the one that signed this command.
        const char* error=command.kind==AprsOtaCommand::ROUTE_OFF ? RF_ROUTE::clearRadioRoute() :
            command.kind==AprsOtaCommand::RELAY ? RF_ROUTE::setRadioRelay(controller.c_str(),command.peer.c_str(),
                command.previous.c_str(),command.next.c_str()) :
            RF_ROUTE::setRadioTarget(controller.c_str(),command.peer.c_str());
        if(error)answer=error;
        else {char text[72];RF_ROUTE::describeRoute(text,sizeof text);answer="OTA "+String(text);}
    } else if(command.kind==AprsOtaCommand::PROFILE) {
        if(!LoRa_Utils::otaProfileSupported(command.radio))answer="OTA UNSUPPORTED PROFILE";
        else {aprsSelectedProfile=command.radio;aprsProfileSelected=true;answer="OTA PROFILE READY (RAM)";}
    } else if(!aprsProfileSelected)answer="OTA SET PROFILE FIRST";
    else if(!LoRa_Utils::configureOtaFastProfile(aprsSelectedProfile,true))answer="OTA PROFILE ERROR";
    else {answer="OTA FAST IN 2S LEASE="+String(command.lease);switchFast=true;}
    recentControl.remember(auth.counter,answer.c_str(),millis());
    // Transmit the application response on the CURRENT profile before any
    // switch. A failed transmit must never trigger the requested transition.
    if(relayExpected) {
        // Long enough for the relay to queue and repeat the whole frame.
        const uint32_t air=LoRa_Utils::otaTimeOnAirMs(packet.length()+3);
        pendingReply={};
        pendingReply.active=true;pendingReply.switchFast=switchFast;pendingReply.returnNormal=returnNormal;
        pendingReply.lease=command.lease;pendingReply.deadline=millis()+2*air+3000;
        pendingReply.controller=controller;pendingReply.local=local;pendingReply.ackId=messageId;
        pendingReply.answer=answer;pendingReply.envelope=envelope;
        Serial.printf("[RFOTA] Reply deferred until the relay repeat (at most %lums)\n",(unsigned long)(2*air+3000));
        return true;
    }
    deferAnswer(controller,local,answer,envelope,messageId.isEmpty()?0:pauseAfterAck(controller,local,messageId),
        switchFast,command.lease,returnNormal);
    return true;
}
void tick() {
    if(pendingReply.active && int32_t(millis()-pendingReply.deadline)>=0)flushPendingReply(pendingReply.paused?"relays have repeated the ack":"relay repeat not heard");
    if(watchdog)esp_task_wdt_reset();
    if(pending && confirmWindow.expired(millis()))rollback();
    if(rebootAt && int32_t(millis()-rebootAt)>=0) {Serial.flush();ESP.restart();}
    auto rendezvousEvent=rendezvous.poll(millis());
    if(rendezvousEvent==Rendezvous::ENTER) {
        if(!LoRa_Utils::setRendezvousProfile(rendezvous.radio,true)) {
            rendezvous.reset();cancel();
        }
    } else if(rendezvousEvent==Rendezvous::RESTORE) {
        RF_ROUTE::stopTransfer();cancel();
        LoRa_Utils::setRendezvousProfile(rendezvous.radio,false);
        rendezvousRecipient[0]=0;
    }
    if(serving) {
        if(server.active() && reports.page(server,millis())) {
            // Keep the transfer lease and the target session alive. Only the
            // physical radio switches, between two fully acknowledged pages.
            if(LoRa_Utils::setOtaFastProfile(false)) {
                sendReport();reports.listen(millis());
            }
            if(!reports.listening && !LoRa_Utils::setOtaFastProfile(true)) {
                server.failure=ServeEngine::SEND;server.state=ServeEngine::FAILED;
            }
        }
        if(reports.listening && server.active() && reports.listenOver(millis()) && !LoRa_Utils::setOtaFastProfile(true)) {
            server.failure=ServeEngine::SEND;server.state=ServeEngine::FAILED;
        }
        if(server.active() && !reports.listening)server.tick(millis(),serverIo);
        lastPacket=millis();profile.activity(lastPacket);RF_ROUTE::keepServing();
        if(!server.active()) {
            serving=reports.listening=false;serverIo.decoded.reset();
            Serial.printf("[RFOTA] Serving ended state=%u failure=%u written=%lu repairs=%lu\n",server.state,server.failure,
                (unsigned long)server.lastWritten,(unsigned long)server.repairs);
            if(profile.mode==ProfileLease::FAST)profile.requestReturn(millis());
            RF_ROUTE::endServing();
        }
    }
    if(deltaApply.state==DeltaApply::RUNNING) {
        // A local update writes the same slot: leave it alone.
        if(isUpdatingOTA)deltaApply.stop();
        // About one page per pass; the radio is served in between.
        const uint32_t started=millis();
        while(deltaApply.state==DeltaApply::RUNNING && uint32_t(millis()-started)<30U)
            if(deltaApply.step()) {
                const bool done=deltaApply.state==DeltaApply::DONE;
                Serial.printf("[RFOTA] Patch %s\n",done?"applied, image verified":"failed");
                if(done) {pages.adopt(deltaTarget.manifest);win=&pages;}
            }
        lastPacket=millis();profile.activity(lastPacket);
    }
    if(armed && (uint32_t(millis()-armedAt)>7200000U || uint32_t(millis()-lastPacket)>60000U)) {
        Serial.println("[RFOTA] Session expired");cancel();
    }
    auto previous=profile.mode;
    auto transition=profile.poll(millis());
    if(transition==ProfileLease::ENTER_FAST) {
        if(!LoRa_Utils::setOtaFastProfile(true))cancel();
        Serial.println("[RFOTA] Temporary fast profile");
    } else if(transition==ProfileLease::RESTORE_NORMAL) {
        LoRa_Utils::setOtaFastProfile(false);
        if(previous==ProfileLease::FAST)cancel(); // inactivity abandons the session
        Serial.println("[RFOTA] Configured radio profile restored");
    }
    if(armed && !serving && profile.mode==ProfileLease::NORMAL && !RF_ROUTE::onTransferProfile() &&
       reports.terminalDue(millis())) {
        const bool sent=sendReport();
        // Let the relays pass the first report on before the second one.
        if(RF_ROUTE::behindRelays())reports.repeatMs=ServeReports::REPEAT_MS+LoRa_Utils::otaTimeOnAirMs(100);
        reports.sentFinal(millis(),sent);
    }
    if(bridgeWatch && uint32_t(millis()-bridgeLast)>7200000U)bridgeStop();
    if(bridgeOn && uint32_t(millis()-bridgeLast)>BRIDGE_IDLE_MS) {
        bridgeStop();Serial.println("[RFOTA] Bridge idle: configured radio profile restored");
    }
    serialCommands();
}
// The image to serve: the running application, or a complete depot slot. A
// compressed slot goes as is when the size is that of its container, decoded
// when it is that of the image.
bool openServed(const uint8_t sha[32],uint32_t size,uint32_t board) {
    serverIo.part=nullptr;serverIo.decoded.reset();
    uint8_t actual[32];
    const esp_partition_t* running=esp_ota_get_running_partition();
    if(board==labota::BOARD && size && size<=running->size && hashPartition(running,size,actual) && !memcmp(actual,sha,32)) {
        serverIo.part=running;return true;
    }
    DepotIndex index;
    if(!depotIo.available || !depotIo.loadIndex(index))return false;
    int slot=index.findStream(sha,size);
    const bool raw=slot>=0;
    if(!raw)slot=index.find(sha,size);
    if(slot<0 || index.slots[slot].board!=board)return false;
    if(!raw && index.slots[slot].stream) {
        serverIo.decoded.reset(new(std::nothrow) DepotImage(depotIo,unsigned(slot),index.slots[slot].stream,size));
        if(!serverIo.decoded)return false;
    }
    serverIo.part=depotIo.partition(unsigned(slot));
    return serverIo.part!=nullptr;
}
bool servedFrame(const uint8_t* f,size_t n) {
    return armed && n>=35 && address(f+27,Config.callsign) && serveSource.accepts(f,n,nonce);
}
bool handle(const uint8_t* f,size_t n) {
    if(n<3||memcmp(f,"\x3c\xff\x7e",3))return false;
    if(n<51||n>255||f[3]!=2)return true;
    if(isUpdatingOTA||!Config.loramodule.txActive||Config.digi.ecoMode!=0) {
        traceHello(f,"drop:radio-unavailable");
        return true;
    }
    size_t body=(size_t(f[17])<<8)|f[18];
    if(server.active() && f[4]==labota::ServeEngine::ACK_OP && !memcmp(f+19,server.target,8)) {
        server.reply(f,n);return true; // the target answering what this station serves
    }
    // One transmission for several stations: no key of ours and no reply. The
    // controller asks each station for its page bitmap in its own session.
    if(armed && !pending && groupTransfer.accepts(f,n,peer)) {
        lastPacket=millis();profile.activity(lastPacket);
        const uint32_t at=get32(f+13);
        if(f[4]==labota::GROUP_DATA)groupTransfer.data(*win,at,f+35,body);
        else groupTransfer.repair(*win,at,f+35,body);
        return true;
    }
    // Data from the station named by SERVE_SOURCE carries no key of ours.
    const bool served=armed && address(f+27,Config.callsign) && serveSource.accepts(f,n,nonce);
    if(!served) {
        if(n!=51+body || !address(f+27,Config.callsign) || !address(f+19,Config.remoteManagement.authController)) {
            traceHello(f,"ignore:length-or-address");
            return true;
        }
        if(!equalTag(f,n)) {
            traceHello(f,"drop:command-auth");
            return true;
        }
    }
    uint32_t offset=get32(f+13);uint8_t op=f[4];
    // A stateless, challenge-correlated proof never arms a new transfer.
    if(op==RADIO_STATE) {if(!body)radioStateReply(f,labota::OK);return true;}
    if(op==HELLO) {
        if(body||memcmp(f+5,"\0\0\0\0\0\0\0\0",8)||!offset) {
            traceHello(f,"drop:format");
            return true;
        }
        if(armed) {
            if(offset==helloCounter && !memcmp(peer,f+19,8))reply(f,labota::OK);
            else reply(f,labota::BUSY);
            return true;
        }
        Preferences p;
        if(!p.begin("rf-ota",false)) {traceHello(f,"error:counter-open");return true;}
        uint32_t previous=p.getUInt("counter",0);
        if(offset<=previous || p.putUInt("counter",offset)!=sizeof(uint32_t)) {
            p.end();
            traceHello(f,offset<=previous?"stale:counter":"error:counter-save");
            // Signed answer with the highest counter: another computer, or
            // one whose clock was ahead, used this station before.
            // At most every 10 s, as anyone can replay an old frame.
            static uint32_t answeredAt=0;
            if(offset<=previous && (!answeredAt || uint32_t(millis()-answeredAt)>=10000U)) {
                staleCounter=previous;reply(f,COUNTER);answeredAt=millis();
            }
            return true;
        }
        p.end();esp_fill_random(nonce,8);memcpy(peer,f+19,8);helloCounter=offset;
        armed=true;armedAt=lastPacket=millis();sessionManifestReady=false;
        if(pending)confirmWindow.heard(armedAt);
        reply(f,labota::OK);
        Serial.println("[RFOTA] Authenticated session armed");return true;
    }
    if(!armed||memcmp(f+5,nonce,8)||(!served && memcmp(peer,f+19,8)))return true;
    if(pending && !served)confirmWindow.heard(millis());
    if(op==RENDEZVOUS || op==MAINTAIN || op==RELEASE) {
        Status result=ORDER;
        if(op==RENDEZVOUS && !pending && body==19 && offset==0 &&
           !RF_ROUTE::busy() && session.state==IDLE && pages.state==IDLE && depotPages.state==IDLE &&
           profile.mode==ProfileLease::NORMAL && rendezvous.phase==Rendezvous::SERVICE) {
            auto selected=RadioProfile::decode(f+35);
            char recipient[9]{};memcpy(recipient,f+46,8);
            if(!AprsOtaCommand::station(recipient) || !LoRa_Utils::otaProfileSupported(selected))result=FORMAT;
            else {
                result=labota::OK;
                // Only a successfully transmitted agreement schedules the switch.
                if(radioStateReply(f,result)) {
                    strcpy(rendezvousRecipient,recipient);rendezvous.prepare(millis(),selected);
                    lastPacket=millis();
                }
                return true;
            }
        } else if(op==MAINTAIN && !body && rendezvous.keep(millis(),offset)) {
            result=labota::OK;lastPacket=millis();
        } else if(op==RELEASE && !body && !offset) {
            if(RF_ROUTE::busy())result=labota::BUSY;
            else {
                if(radioStateReply(f,labota::OK)) {
                    if(rendezvous.phase!=Rendezvous::SERVICE)rendezvous.leave(millis());
                    cancel();if(RF_ROUTE::routedReply())RF_ROUTE::holdService();
                }
                return true;
            }
        }
        radioStateReply(f,result);return true;
    }
    if(rendezvous.phase!=Rendezvous::SERVICE) {reply(f,labota::BUSY);return true;}
    lastPacket=millis();profile.activity(lastPacket);Status result=FORMAT;
    // Authenticated restart, accepted in any state, including while serving.
    if(op==RESTART)result=body||offset?FORMAT:labota::OK;
    else if(op==PREPARE_FAST) {
        FastProfileRequest candidate;
        if(pending || session.state!=IDLE || pages.state!=IDLE || depotPages.state!=IDLE ||
           !FastProfileRequest::decode(f+35,body,candidate) ||
           (candidate.custom && !LoRa_Utils::otaProfileSupported(candidate.radio)))result=FORMAT;
        else {
            // Schedule only after the ACK has finished transmitting below.
            result=ORDER;
            if(profile.mode==ProfileLease::WAIT_FAST && candidate==proposedFast)result=labota::OK;
            else if(profile.mode==ProfileLease::NORMAL &&
                    LoRa_Utils::configureOtaFastProfile(candidate.radio,candidate.custom)) {
                proposedFast=candidate;result=labota::OK;
            }
        }
    }
    else if(op==RETURN_NORMAL)result=body?FORMAT:labota::OK;
    else if(op==GET_STATUS || op==NETWORK_STATUS || op==25)result=body?FORMAT:labota::OK;
    else if(op==CONFIRM) {
        uint8_t expected[32],actual[32];uint32_t bytes=0;
        if(!radioReady || body!=32)result=ORDER;
        else if(!runningManifest(expected,bytes) || memcmp(expected,f+35,32) ||
                copyRunningImageSha(esp_ota_get_running_partition(),actual)!=bytes || memcmp(expected,actual,32))result=VERIFY;
        else if(pending && esp_ota_mark_app_valid_cancel_rollback()!=ESP_OK)result=STORAGE;
        else {
            pending=false;if(watchdog)esp_task_wdt_delete(nullptr);watchdog=false;
            result=labota::OK;Serial.println("[RFOTA] Radio-confirmed application validated");
        }
    }
#ifdef RFOTA_DIAGNOSTICS
    else if(op==23 && !pending && !body) {
        result=pages.state==RECEIVING && pages.written==offset && pages.pageSize(offset)==PAGE_BYTES &&
            pageStorage.armPowerCut(offset)?labota::OK:ORDER;
    }
    else if(op==24)result=body?FORMAT:labota::OK;
    else if(op==20 && !pending && body==4) {dropWindowOnce=get32(f+35);result=labota::OK;}
    else if(op==TEST_REBOOT && !pending && body==0) {result=labota::OK;rebootAt=millis()+400;}
    else if(op==TEST_FAIL_ONCE && !pending && (session.state==READY || pages.state==READY) && body==0) {
        Preferences p;
        if(p.begin("rf-ota",false)) {result=p.putBool("fail-once",true)==1?labota::OK:STORAGE;p.end();}
        else result=STORAGE;
    }
#endif
    else if(op==REACTIVATE && !pending && body==32 && session.state==IDLE) {
        Preferences p;uint8_t expected[32],actual[32];uint32_t addr=0,bytes=0;
        bool found=p.begin("rf-ota",true);
        if(found) {addr=p.getUInt("candidate",0);bytes=p.getUInt("size",0);found=p.getBytes("sha",expected,32)==32;p.end();}
        auto part=esp_ota_get_next_update_partition(nullptr);
        if(!found || !part || part->address!=addr || memcmp(expected,f+35,32) ||
           !hashPartition(part,bytes,actual) || memcmp(expected,actual,32))result=VERIFY;
        else if((result=signedReactivation(bytes,expected))!=labota::OK) {}
        else if(!markRadioActivation() || esp_ota_set_boot_partition(part)!=ESP_OK)result=STORAGE;
        else {result=labota::OK;rebootAt=millis()+400;}
    }
    else if(pending)result=labota::BUSY;
#ifdef RFOTA_DIAGNOSTICS
    else if(op==26) {
        // Benchmark only: verify the completed sample by reading inactive flash.
        // This never marks an image READY and cannot permit activation.
        result=!body && pages.state==RECEIVING && offset==pages.manifest.size && pages.written==offset &&
            pageStorage.verifySample(pages.manifest)?labota::OK:VERIFY;
    }
#endif
    else if(op==SERVE_STATUS || op==DEPOT_STATUS || op==DELTA_STATUS)result=body?FORMAT:labota::OK;
    else if(op==DELTA_APPLY) {
        if(body || !offset)result=FORMAT;
        else if(deltaApply.state!=DeltaApply::IDLE)
            result=offset!=deltaApply.patchBytes?FORMAT:deltaApply.state==DeltaApply::FAILED?VERIFY:labota::OK;
        else result=offset!=depotPages.manifest.size?ORDER:startDelta();
    }
    else if(op==DEPOT_SELECT) {
        // Next manifest goes to a depot slot (0 or 1, +0x80 to discard its
        // resume point) instead of the inactive application slot; 255 returns
        // to the application slot. Slot 0 of a 4 MB board with table P2 is its
        // patch partition, which takes no complete image.
        if(body!=1 || offset)result=FORMAT;
        else if(session.state!=IDLE || pages.state!=IDLE || depotPages.state!=IDLE)result=labota::BUSY;
        else if(f[35]==255) {win=&pages;result=labota::OK;}
        else if((f[35]&0x7f)>=DEPOT_SLOTS || !depotIo.patchBytes(f[35]&0x7f) || !depotStorage.select(f[35]&0x7f))result=ORDER;
        // Bit 7: discard this slot's resume point first, like ABORT for the application slot.
        else if((f[35]&0x80) && !depotStorage.discard())result=STORAGE;
        else {win=&depotPages;result=labota::OK;}
    }
    else if(op==SERVE_STOP) {result=body?FORMAT:labota::OK;if(!body)server.stop();}
    else if(op==SERVE) {
        // target 8, target session nonce 8, size 4, SHA-256 32, board 4,
        // target's durable offset 4, reply timeout in ms 4. The image may be
        // the running application or a complete depot slot.
        uint32_t size=get32(f+51);
        const bool relayed=RF_ROUTE::servesTarget(f+35,f+43);
        // Byte 65: 1 asks for reports; above, also the seconds to listen for
        // orders on the normal profile, for a controller behind relays.
        const bool behind=RF_ROUTE::behindRelays();
        const bool report=body==65 && (behind?f[99]>1 && f[99]<=ServeReports::MAX_LISTEN_S:f[99]==1) &&
            (profile.mode==ProfileLease::FAST || (relayed && RF_ROUTE::onTransferProfile()));
        // The same order again: only its answer was lost.
        if(server.active() && body==servedOrderSize && !memcmp(servedOrder,f+35,body))result=labota::OK;
        else if((body!=64 && !report) || (relayed && behind && !report) || offset)result=FORMAT;
        else if(server.active() || session.state!=IDLE || pages.state!=IDLE || depotPages.state!=IDLE ||
                (RF_ROUTE::busy() && !relayed))result=labota::BUSY;
        else if(!openServed(f+55,size,get32(f+87)))result=VERIFY;
        else {
            // Same rule as a relay: a station sharing the target's callsign
            // is known to it by its tactical name.
            String name=Config.callsign;
            if(address(f+35,name) && !Config.tacticalCallsign.isEmpty())name=Config.tacticalCallsign;
            uint8_t self[8]{};memcpy(self,name.c_str(),std::min(size_t(8),size_t(name.length())));
            result=server.begin(self,f+35,f+43,size,get32(f+91),get32(f+95))?labota::OK:FORMAT;
            if(result==labota::OK) {
                serving=true;servedOrderSize=body;memcpy(servedOrder,f+35,body);
                reports.begin(report,millis(),server.position);
                if(behind)reports.listenMs=uint32_t(f[99])*1000;
            }
            if(result==labota::OK)Serial.printf("[RFOTA] Serving %lu bytes from %lu\n",(unsigned long)size,(unsigned long)get32(f+91));
        }
    }
    else if(op==MANIFEST_OP) {
        // Operator-signed manifest for the next WINDOW_START of this session.
        sessionManifestReady=false;
        // Offset 1: the operator accepts a version older than the running one.
        if(offset>1 || body!=MANIFEST_BYTES)result=FORMAT;
        else if(session.state!=IDLE)result=ORDER;
        else if(OTA_SIGNING::policy()==OTA_SIGNING::Policy::Unreadable)result=STORAGE;
        else if((result=verifyWithCurrentKeys(f+35))==labota::OK && !offset &&
                (win==&pages || f[37]==PACKAGE_DELTA) && get32(f+39)==BOARD &&
                labota::olderVersion(reinterpret_cast<const char*>(f+115),MANIFEST_VERSION,versionNumber.c_str(),versionNumber.length()))
            result=labota::OLDER;
        else if(result==labota::OK) {
            memcpy(sessionManifest,f+35,MANIFEST_BYTES);sessionManifestReady=true;
        }
    }
    else if(op==labota::SERVE_SOURCE) {
        // Signed by the controller, after the signed manifest of this session.
        result=offset || win->state==IDLE || !win->manifest.size?ORDER:
            serveSource.set(f+35,body)?labota::OK:FORMAT;
    }
    else if(op==labota::GROUP_JOIN) {
        // Signed by the controller, after the signed manifest of this session.
        result=offset || win->state!=RECEIVING?ORDER:groupTransfer.join(f+35,body)?labota::OK:FORMAT;
    }
    else if(op==WINDOW_START) {
        groupTransfer.clear();
        serveSource.clear(); // a new manifest needs a new serving authorisation
        if(offset || session.state!=IDLE)result=ORDER;
        else if((result=signedWindowStart(f+35,body))==labota::OK)result=win->start(f+35,body);
    }
    else if(op==WINDOW_DATA) {
#ifdef RFOTA_DIAGNOSTICS
        if(pageStorage.cutPaused)return true;
        unsigned index=(offset%PAGE_BYTES)/pages.geometry.chunk;
        uint32_t bit=index<32?uint32_t(1)<<index:0;
        if(dropWindowOnce&bit) {dropWindowOnce&=~bit;return true;}
#endif
        result=win->data(offset,f+35,body);
    }
    else if(op==WINDOW_QUERY) {
        result=body==win->geometry.bitmapBytes() && win->state!=IDLE && offset%PAGE_BYTES==0 && offset<win->manifest.size &&
            WindowBits::decode(f+35,body)==win->geometry.mask(win->pageSize(offset))?labota::OK:FORMAT;
#ifdef RFOTA_DIAGNOSTICS
        if(result==labota::OK && pageStorage.cutPaused)result=labota::BUSY;
#endif
    }
    else if(op==WINDOW_FINISH)result=body || offset!=win->manifest.size?FORMAT:win->finish();
    else if(op==WINDOW_ACTIVATE) {
        if(win!=&pages)result=ORDER;
        else if(body || offset!=pages.manifest.size)result=FORMAT;
        else if((result=signedActivation())==labota::OK)result=markRadioActivation()?pages.activate():STORAGE;
    }
    else if(op==START) {
        WindowManifest saved;uint32_t committed;
        if((result=legacyAllowed())!=labota::OK) {}
        else result=pages.state!=IDLE || pageStorage.load(saved,committed)?labota::BUSY:session.accept(op,offset,f+35,body);
    }
    else if(op==ACTIVATE && (result=legacyAllowed())!=labota::OK) {}
    else if(op==ABORT && !body) {
        // The signed manifest of a discarded transfer goes with it.
        deltaApply.stop();
        result=win->discard();
        if(result==labota::OK && !clearStoredManifest(storedManifestName()))result=STORAGE;
    }
    else result=session.accept(op,offset,f+35,body);
    // A burst carries no per-block ACK. Its bitmap query reports all holes.
    if(op==WINDOW_DATA)return true;
    reply(f,result);
    if(result==labota::OK && op==PREPARE_FAST)profile.prepare(millis(),proposedFast.lease);
    if(result==labota::OK && op==RETURN_NORMAL)profile.requestReturn(millis());
    if(result==labota::OK && (op==ACTIVATE || op==WINDOW_ACTIVATE || op==RESTART))rebootAt=millis()+400;
    if(result==labota::OK && op==ABORT) {cancel();if(RF_ROUTE::routedReply())RF_ROUTE::holdService();}
    if(op!=DATA || result!=labota::OK) {
        // Window operations report the page position and the durable bytes.
        bool windowOp=op>=WINDOW_START && op<=WINDOW_ACTIVATE;
        Serial.printf("[RFOTA] op=%u status=%u request=%lu written=%lu%s\n",op,result,(unsigned long)offset,
            (unsigned long)(windowOp?win->written:session.written),served?" served":"");
    }
    return true;
}
}
#endif
