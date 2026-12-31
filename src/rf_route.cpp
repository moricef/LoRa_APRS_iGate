#include "config_file_store.h"
#include "rf_route.h"
#include "remote_auth.h"
#ifdef ENABLE_RF_ROUTE
#include <Arduino.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <SPIFFS.h>
#include <ArduinoJson.h>
#include "json_text.h"
#include <ESPAsyncWebServer.h>
#include <mbedtls/md.h>
#include <mbedtls/base64.h>
#include <atomic>
#include "configuration.h"
#include "lora_utils.h"
#include "rf_ota.h"
#include "profile_lease.h"
#include "session.h"
#include "route_frame.h"
#include "page_cache.h"
#include "relay_diagnostics.h"
#include "service_hold.h"
extern Configuration Config;
namespace {
constexpr uint8_t ROLE_OFF=0,ROLE_RELAY=1,ROLE_TARGET=2;
uint8_t role=ROLE_OFF,key[32]{};char controller[9]{},target[9]{},via[9]{};
// Neighbours of a relay in a chain: the hop it listens to on the way down
// and the hop it forwards to. A single relay has the controller and the target.
char previousHop[9]{},nextHop[9]{};
labota::ServiceHold hold;
std::atomic<bool> paused{false};std::atomic<int> reportedProfile{0};
std::atomic<bool> active{false};std::atomic<uint32_t> rebootAt{0};
uint32_t started=0,lastPacket=0;bool replyContext=false;
bool stateProbeOnly=false;
uint32_t bootId=0;
labota::ProfileLease profile;
// The relay next to the target may serve it an image. The controller then also
// sends orders to that relay itself, through the relays before it.
uint8_t targetNonce[8]{},expectedStation[8]{};bool localContext=false;
uint8_t expectedNonce[8]{};uint32_t expectedOffset=0;uint8_t expectedOp=0;
labota::FastProfileRequest proposedFast;
std::atomic<uint32_t> profileRejections{0};
labota::PageCache cache;
#ifdef RFOTA_ROUTE_DIAGNOSTICS
routeota::RelayFault fault;
uint32_t faultMode=0,faultBase=0,faultValue=0;
uint32_t faultArms=0,faultAttempts=0,faultStorageErrors=0;
void executeFault(uint32_t value) {
    // Durable witness distinguishes the intended injection from an unrelated reset.
    Preferences p;
    ++faultAttempts;
    if(!p.begin("ota-diag",false)) {++faultStorageErrors;fault.clear();return;}
    uint32_t witness[3]={fault.mode,fault.base,value};
    bool saved=p.putBytes("fault",witness,sizeof witness)==sizeof witness;p.end();
    fault.clear();
    if(saved)ESP.restart();else ++faultStorageErrors;
}
#endif
labota::WindowBits queuedBlocks,queryMask;
uint8_t queuedQuery[67]{};size_t queuedQuerySize=0;
uint8_t repairRound=0;
uint32_t knownBase=0,nextCacheSend=0;
labota::WindowBits knownBits;
uint8_t knownNonce[8]{};
std::atomic<uint32_t> cacheHits{0},cachedBlocks{0};
std::atomic<uint32_t> localRepairBlocks{0};
std::atomic<uint32_t> requests{0},responses{0},badTags{0},wrongPhase{0},txErrors{0};
bool address(const uint8_t* p,const char* s) {
    uint8_t b[8]{};size_t n=strlen(s);if(!n||n>8)return false;memcpy(b,s,n);return !memcmp(b,p,8);
}
bool decodeKey(const char* encoded,uint8_t* out) {
    if(strlen(encoded)!=43)return false;
    char b[45]{};for(int i=0;i<43;i++)b[i]=encoded[i]=='-'?'+':encoded[i]=='_'?'/':encoded[i];
    b[43]='=';size_t n=0;
    return mbedtls_base64_decode(out,32,&n,reinterpret_cast<uint8_t*>(b),44)==0 && n==32;
}
bool tag(const uint8_t* f,size_t n,uint8_t digest[32]) {
    constexpr char domain[]="LORA-APRS-OTA-HOP1";uint8_t message[280];
    if(n>239)return false;
    memcpy(message,domain,sizeof(domain)-1);memcpy(message+sizeof(domain)-1,f,n);
    return mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),key,32,message,n+sizeof(domain)-1,digest)==0;
}
bool verified(const uint8_t* f,size_t n) {
    uint8_t digest[32];if(!tag(f,n-16,digest))return false;
    uint8_t diff=0;for(int i=0;i<16;i++)diff|=digest[i]^f[n-16+i];return !diff;
}
size_t encode(uint8_t phase,const uint8_t* inner,size_t n,uint8_t* out) {
    uint8_t source[8]{};
    const char* hop=(phase==routeota::CONTROLLER_RELAY)?controller:(phase==routeota::TARGET_RELAY)?target:via;
    memcpy(source,hop,strlen(hop));
    size_t count=routeota::envelope(phase,source,inner,n,out);uint8_t digest[32];
    if(!count||!tag(out,count,digest))return 0;
    memcpy(out+count,digest,16);return count+16;
}
void stop() {
#ifdef RFOTA_ROUTE_DIAGNOSTICS
    fault.clear();
#endif
    active=false;
    if(profile.mode!=labota::ProfileLease::NORMAL)LoRa_Utils::setOtaFastProfile(false);
    profile.reset();reportedProfile=0;expectedOp=0;
    queuedBlocks=0;queuedQuerySize=0;cache.clear();
    knownBits=0;memset(knownNonce,0,8);
}
bool validName(const char* s) {return s && strlen(s) && strlen(s)<=8;}
bool saveKey(uint8_t mode,const char* src,const char* dst,const char* relay,const uint8_t k[32],
        const char* before=nullptr,const char* after=nullptr) {
    if(!validName(src)||!validName(dst)||!validName(relay))return false;
    if(!before)before=src;
    if(!after)after=dst;
    if(!validName(before)||!validName(after))return false;
    Preferences p;if(!p.begin("ota-route",false))return false;
    p.remove("role"); // written last: a power cut leaves no role rather than a mixed route
    bool ok=p.putString("controller",src)==strlen(src) && p.putString("target",dst)==strlen(dst) &&
        p.putString("via",relay)==strlen(relay) && p.putString("prev",before)==strlen(before) &&
        p.putString("next",after)==strlen(after) && p.putBytes("key",k,32)==32 && p.putUChar("role",mode)==1;
    p.end();return ok;
}
bool save(uint8_t mode,const char* src,const char* dst,const char* relay,const char* encoded) {
    uint8_t k[32];if(!decodeKey(encoded,k))return false;
    bool ok=saveKey(mode,src,dst,relay,k);memset(k,0,sizeof k);return ok;
}
// The network route key lives in its own namespace: clearing or restoring a
// route must not remove the key installed with the station secret.
constexpr char kNetKeyNamespace[]="ota-netkey";
bool loadNetworkKey(uint8_t k[32]) {
    Preferences p;if(!p.begin(kNetKeyNamespace,true))return false;
    bool ok=p.getBytesLength("key")==32 && p.getBytes("key",k,32)==32;p.end();return ok;
}
#if defined(RFOTA_DIAGNOSTICS) || defined(RFOTA_ROUTE_DIAGNOSTICS)
bool authenticated(AsyncWebServerRequest* r) {
    if(Config.webadmin.active) {
        if(r->authenticate(Config.webadmin.username.c_str(),Config.webadmin.password.c_str()))return true;
    } else if(Config.ota.username.length() && Config.ota.password.length()) {
        if(r->authenticate(Config.ota.username.c_str(),Config.ota.password.c_str()))return true;
    } else if(Config.wifiAutoAP.password.length()>=8) {
        if(r->authenticate("ota-lab",Config.wifiAutoAP.password.c_str()))return true;
    }
    r->requestAuthentication();return false;
}
#endif
}
namespace RF_ROUTE {
void recoverConfiguration() {
    if(SPIFFS.begin(false))CONFIG_FILE::recover(SPIFFS);
}
void begin() {
    bootId=esp_random();
#ifdef RFOTA_ROUTE_DIAGNOSTICS
    Preferences diag;
    if(diag.begin("ota-diag",true)) {
        uint32_t witness[3]{};
        if(diag.getBytes("fault",witness,sizeof witness)==sizeof witness) {
            faultMode=witness[0];faultBase=witness[1];faultValue=witness[2];
        }
        diag.end();
    }
#endif
    Preferences p;if(!p.begin("ota-route",true))return;
    uint8_t r=p.getUChar("role",0);String src=p.getString("controller",""),dst=p.getString("target",""),hop=p.getString("via","");
    if((r==ROLE_RELAY||r==ROLE_TARGET) && src.length() && src.length()<=8 && dst.length() && dst.length()<=8 && hop.length() && hop.length()<=8 && p.getBytes("key",key,32)==32) {
        strcpy(controller,src.c_str());strcpy(target,dst.c_str());strcpy(via,hop.c_str());role=r;
        // Routes saved before relay chains existed have no neighbours stored.
        // isKey() first: Preferences logs an error for every missing string key.
        String before=p.isKey("prev")?p.getString("prev",src):src;
        String after=p.isKey("next")?p.getString("next",dst):dst;
        if(!before.length() || before.length()>8)before=src;
        if(!after.length() || after.length()>8)after=dst;
        strcpy(previousHop,before.c_str());strcpy(nextHop,after.c_str());
    }
    p.end();
    Serial.printf("[RFROUTE] role=%u controller=%s target=%s previous=%s next=%s\n",role,controller,target,previousHop,nextHop);
}
bool busy() {return role==ROLE_RELAY && active;}
void holdService() {hold.start(millis(),labota::ServiceHold::duration(LoRa_Utils::otaTimeOnAirMs(162)));}
bool serviceHeld() {return hold.active(millis());}
void stopTransfer() {stop();}
bool requiresRelay() {return role==ROLE_TARGET;}
bool servesTarget(const uint8_t name[8],const uint8_t nonce[8]) {
    // Only the relay that hears the target itself, for the session whose
    // orders it has just relayed.
    return busy() && !strcmp(nextHop,target) && address(name,target) && !memcmp(nonce,targetNonce,8);
}
bool onTransferProfile() {return profile.mode!=labota::ProfileLease::NORMAL;}
void keepServing() {if(busy()) {lastPacket=millis();profile.activity(lastPacket);}}
void endServing() {if(busy()) {lastPacket=millis();profile.requestReturn(lastPacket);}}
bool behindRelays() {return role==ROLE_RELAY && strcmp(previousHop,controller);}
void sendUpstream(bool on) {localContext=on && role==ROLE_RELAY;}
bool routedReply() {return replyContext || localContext;}
size_t wrapReply(const uint8_t* f,size_t n,uint8_t* out) {
    return replyContext?encode(routeota::TARGET_RELAY,f,n,out):localContext?encode(routeota::RELAY_CONTROLLER,f,n,out):0;
}
bool configureTarget(const char* src,const char* relay,const char* encoded) {return save(ROLE_TARGET,src,Config.callsign.c_str(),relay,encoded);}
bool networkKeyConfigured() {uint8_t k[32];bool ok=loadNetworkKey(k);memset(k,0,sizeof k);return ok;}
bool networkKeyFingerprint(char out[7]) {
    uint8_t k[32];if(!loadNetworkKey(k))return false;
    String f=REMOTE_AUTH::keyFingerprint(k);memset(k,0,sizeof k);
    if(f.length()!=6)return false;
    memcpy(out,f.c_str(),7);
    return true;
}
const char* replaceNetworkKey(const char* encoded) {
    uint8_t k[32];
    if(!encoded||!decodeKey(encoded,k))return "Route key must be 32 bytes encoded as 43 Base64URL characters without padding";
    if(busy()||RF_OTA::busy()) {memset(k,0,sizeof k);return "Route key not changed: a radio update is in progress";}
    Preferences p;bool ok=false;
    if(p.begin(kNetKeyNamespace,false)) {ok=p.putBytes("key",k,32)==32;p.end();}
    // A configured route keeps its own copy of the key: replace it as well.
    if(ok && role!=ROLE_OFF) {
        ok=false;
        if(p.begin("ota-route",false)) {ok=p.putBytes("key",k,32)==32;p.end();}
        if(ok)memcpy(key,k,32);
    }
    memset(k,0,sizeof k);
    return ok?nullptr:"Route key storage error";
}
bool clearNetworkKey() {
    Preferences p;if(!p.begin(kNetKeyNamespace,false))return false;
    p.clear();p.end();return !networkKeyConfigured();
}
// Applied at once, without a reboot, so a chain can be set up from the
// controller. Refused while this station relays or receives an image.
const char* setRadioRoute(uint8_t mode,const char* src,const char* peer,const char* before=nullptr,const char* after=nullptr) {
    if(busy()||RF_OTA::busy())return "OTA BUSY";
    if(mode==ROLE_OFF) {
        Preferences p;if(!p.begin("ota-route",false))return "OTA ROUTE STORAGE ERROR";
        const bool cleared=p.clear() && p.getUChar("role",ROLE_OFF)==ROLE_OFF;p.end();
        if(!cleared)return "OTA ROUTE STORAGE ERROR"; // the role would come back at the next boot
        role=ROLE_OFF;memset(key,0,sizeof key);controller[0]=target[0]=via[0]=previousHop[0]=nextHop[0]=0;
        Serial.println("[RFROUTE] route cleared by RF");return nullptr;
    }
    const char* self=Config.callsign.c_str();
    if(!validName(src)||!validName(peer))return "OTA ROUTE BAD NAME";
    if(mode==ROLE_RELAY)self=routeota::relayAddress(self,Config.tacticalCallsign.c_str(),peer);
    if(!validName(self))return "OTA ROUTE CALLSIGN TOO LONG";
    if(!strcmp(peer,self)||!strcmp(peer,src))return "OTA ROUTE BAD NAME";
    const char* dst=mode==ROLE_RELAY?peer:self;
    const char* hop=mode==ROLE_RELAY?self:peer;
    if(!before || !*before)before=src;
    if(!after || !*after)after=dst;
    if(mode==ROLE_RELAY) {
        if(!validName(before)||!validName(after)||!routeota::validNeighbours(self,src,dst,before,after))
            return "OTA ROUTE BAD NAME";
    } else {before=src;after=dst;}
    uint8_t k[32];if(!loadNetworkKey(k))return "OTA ROUTE NO KEY";
    if(!saveKey(mode,src,dst,hop,k,before,after)) {memset(k,0,sizeof k);return "OTA ROUTE STORAGE ERROR";}
    memcpy(key,k,32);memset(k,0,sizeof k);
    strcpy(controller,src);strcpy(target,dst);strcpy(via,hop);strcpy(previousHop,before);strcpy(nextHop,after);role=mode;
    Serial.printf("[RFROUTE] role=%u controller=%s target=%s via=%s previous=%s next=%s set by RF\n",
        role,controller,target,via,previousHop,nextHop);
    return nullptr;
}
const char* setRadioRelay(const char* src,const char* targetName,const char* before,const char* after) {
    return setRadioRoute(ROLE_RELAY,src,targetName,before,after);
}
const char* setRadioTarget(const char* src,const char* relayName) {return setRadioRoute(ROLE_TARGET,src,relayName);}
const char* clearRadioRoute() {return setRadioRoute(ROLE_OFF,nullptr,nullptr);}
void describeRoute(char* out,size_t n) {
    const char* keyState=networkKeyConfigured()?"KEY=1":"KEY=0";
    if(role==ROLE_RELAY && (strcmp(previousHop,controller) || strcmp(nextHop,target)))
        snprintf(out,n,"ROUTE RELAY %s>%s FROM %s TO %s %s",controller,target,previousHop,nextHop,keyState);
    else if(role==ROLE_RELAY)snprintf(out,n,"ROUTE RELAY %s>%s %s",controller,target,keyState);
    else if(role==ROLE_TARGET)snprintf(out,n,"ROUTE TARGET VIA %s FROM %s %s",via,controller,keyState);
    else snprintf(out,n,"ROUTE OFF %s",keyState);
}
void tick() {
    uint32_t now=millis(),reset=rebootAt.load();
    if(reset && int32_t(now-reset)>=0)ESP.restart();
    if(role!=ROLE_RELAY)return;
    if(active && (uint32_t(now-lastPacket)>60000U || uint32_t(now-started)>7200000U))stop();
    auto previous=profile.mode;auto transition=profile.poll(now);
    if(transition==labota::ProfileLease::ENTER_FAST) {
        if(!LoRa_Utils::setOtaFastProfile(true))stop();
    } else if(transition==labota::ProfileLease::RESTORE_NORMAL) {
        LoRa_Utils::setOtaFastProfile(false);
        if(previous==labota::ProfileLease::FAST)stop();
    }
    reportedProfile=int(profile.mode);
    // Controller uploads a burst while this relay only listens. Once queried,
    // the relay owns the channel, forwards cached blocks, then asks for a bitmap.
    if(active && queuedQuerySize && int32_t(now-nextCacheSend)>=0) {
        uint8_t out[255];size_t count=0;
        if(queuedBlocks) {
            unsigned index=queuedBlocks.popFirst();
            uint8_t inner[255];size_t size=cache.frame(index,inner);
            count=size?encode(routeota::RELAY_TARGET,inner,size,out):0;
            ++cacheHits;
        } else {
            count=encode(routeota::RELAY_TARGET,queuedQuery,queuedQuerySize,out);
            queuedQuerySize=0;
        }
        bool sent=count && LoRa_Utils::sendOtaFrame(out,count);
        if(!sent)++txErrors;else ++requests;
#ifdef RFOTA_ROUTE_DIAGNOSTICS
        if(sent && queuedBlocks && fault.afterBlock(expectedOffset,expectedNonce))executeFault(fault.forwarded);
#endif
        lastPacket=millis();profile.activity(lastPacket);
        nextCacheSend=millis()+(queuedBlocks?5:80); // allow the target's page commit before the query
    }
}
// Correlate both consoles with the op=6 offset in Graywolf's transfer log.
// Never print the frame, session nonce, or an untrusted station string.
static void traceHello(const routeota::View& v,const char* action) {
    const char* kind=routeota::helloKind(v);
    if(!kind)return;
    Serial.printf("[RFROUTE] HELLO offset=%lu role=%u phase=%u %s %s\n",
        (unsigned long)labota::get32(v.inner+13),unsigned(role),unsigned(v.phase),kind,action);
}
bool handle(const uint8_t* f,size_t n) {
    if(n<3||memcmp(f,"\x3c\xff\x7d",3))return false;
    routeota::View v;
    if(!routeota::parse(f,n,v)) {
        if(role)++badTags;
        return true;
    }
    if(!role) {traceHello(v,"ignore:no-route");return true;}
    if(!verified(f,n)) {
        ++badTags;
        traceHello(v,"drop:route-auth");
        return true;
    }
    const uint8_t* inner=v.inner;
    if(role==ROLE_RELAY && paused) {++wrongPhase;traceHello(v,"drop:paused");return true;}
    if(role==ROLE_TARGET) {
        if(v.phase!=routeota::RELAY_TARGET || !address(v.hopSource,via) || !address(inner+19,controller) || !address(inner+27,target) || inner[4]==128) {
            ++wrongPhase;
            traceHello(v,"ignore:phase-or-address");
            return true;
        }
        traceHello(v,"deliver");
        ++requests;replyContext=true;RF_OTA::handle(inner,v.size);replyContext=false;return true;
    }
    const bool toTarget=address(inner+27,target);
    if(routeota::downstreamFrom(v,controller,previousHop) && address(inner+19,controller) && !toTarget &&
       address(inner+27,Config.callsign.c_str()) && inner[4]!=128) {
        // An order for this station itself, which its own session authenticates.
        if(active) {lastPacket=millis();profile.activity(lastPacket);}
        localContext=true;RF_OTA::handle(inner,v.size);localContext=false;return true;
    }
    if(routeota::downstreamFrom(v,controller,previousHop) && address(inner+19,controller) && inner[4]!=128 &&
       (toTarget || routeota::relayOrder(inner[4],strcmp(nextHop,target)))) {
        if(inner[4]==routeota::TEST_RELAY_FAULT) {
#ifdef RFOTA_ROUTE_DIAGNOSTICS
            if(fault.arm(inner,v.size,active.load(),expectedNonce))++faultArms;else ++wrongPhase;
#else
            ++wrongPhase;
#endif
            return true;
        }
        if(inner[4]==routeota::TEST_RELAY_RESTART) {
#if defined(RFOTA_ROUTE_DIAGNOSTICS)
            if(routeota::restartMatchesSession(inner,v.size,active.load(),expectedNonce))
                rebootAt=millis()+100;
            else ++wrongPhase;
#else
            ++wrongPhase;
#endif
            return true; // diagnostic is local to the relay, never forwarded
        }
        if(inner[4]==11) {
            labota::FastProfileRequest candidate;
            bool accepted=labota::FastProfileRequest::decode(inner+35,v.size-51,candidate);
            accepted=accepted && (!candidate.custom || LoRa_Utils::otaProfileSupported(candidate.radio));
            if(accepted && profile.mode==labota::ProfileLease::WAIT_FAST)accepted=candidate==proposedFast;
            else if(accepted)accepted=profile.mode==labota::ProfileLease::NORMAL &&
                LoRa_Utils::configureOtaFastProfile(candidate.radio,candidate.custom);
            if(!accepted) {++profileRejections;return true;}
            proposedFast=candidate;
        }
        stateProbeOnly=inner[4]==32 && !active;
        if(!active) {active=true;started=millis();}
        lastPacket=millis();profile.activity(lastPacket);
        expectedOp=inner[4];expectedOffset=labota::get32(inner+13);memcpy(expectedNonce,inner+5,8);
        memcpy(expectedStation,inner+27,8);
        if(toTarget)memcpy(targetNonce,inner+5,8);
#ifdef RFOTA_ROUTE_DIAGNOSTICS
        if(expectedOp==6 || expectedOp==labota::WINDOW_START)fault.clear();
#endif
        if(toTarget && (expectedOp==6 || expectedOp==labota::WINDOW_START)) {cache.clear();queuedQuerySize=0;queuedBlocks=0;knownBits=0;}
        if(expectedOp==labota::WINDOW_START) {
            labota::WindowGeometry wanted;
            if(!labota::WindowGeometry::fromManifest(inner+35,v.size-51,wanted) || wanted.chunk>routeota::CHUNK) {++wrongPhase;return true;}
            cache.geometry=wanted;
        }
        if(expectedOp==labota::WINDOW_DATA) {
            if(cache.put(inner,v.size))++cachedBlocks;else ++wrongPhase;
            return true;
        }
        if(expectedOp==labota::WINDOW_QUERY && v.size==51+cache.geometry.bitmapBytes()) {
            queryMask=labota::WindowBits::decode(inner+35,cache.geometry.bitmapBytes());repairRound=0;
            if(knownBase!=expectedOffset || memcmp(knownNonce,expectedNonce,8)) {
                knownBase=expectedOffset;memcpy(knownNonce,expectedNonce,8);knownBits=0;
            }
            memcpy(queuedQuery,inner,v.size);queuedQuerySize=v.size;
            queuedBlocks=cache.available(expectedOffset,expectedNonce)&queryMask&~knownBits;
            nextCacheSend=millis()+10;
            return true;
        }
        uint8_t out[255];size_t count=encode(routeota::RELAY_TARGET,inner,v.size,out);
        bool sent=count && LoRa_Utils::sendOtaFrame(out,count);
        if(!sent)++txErrors;else ++requests;
        traceHello(v,sent?"forward:down":"error:down");
    } else if(routeota::upstreamFrom(v,target,nextHop) && address(inner+27,controller) &&
              routeota::serveReport(inner,v.size,target) && !(active && !memcmp(inner+19,expectedStation,8) && expectedOp==routeota::SERVE_STATUS_OP)) {
        // Unsolicited progress of the serving station, heard while this relay is
        // back in ordinary service. It opens no session here.
        uint8_t out[255];size_t count=encode(routeota::RELAY_CONTROLLER,inner,v.size,out);
        if(count && LoRa_Utils::sendOtaFrame(out,count))++responses;else ++txErrors;
    } else if(routeota::upstreamFrom(v,target,nextHop) && active && !memcmp(inner+19,expectedStation,8) && address(inner+27,controller) &&
              inner[4]==128 && v.size>=57 && inner[35]==expectedOp && labota::get32(inner+13)==expectedOffset &&
              (expectedOp==6 || !memcmp(inner+5,expectedNonce,8))) {
        lastPacket=millis();profile.activity(lastPacket);
        if(expectedOp==labota::WINDOW_QUERY && v.size==57+cache.geometry.bitmapBytes() && inner[36]==0) {
            knownBits=labota::WindowBits::decode(inner+41,cache.geometry.bitmapBytes());
#ifdef RFOTA_ROUTE_DIAGNOSTICS
            uint32_t written=labota::get32(inner+37);
            if(fault.afterBitmap(expectedOffset,expectedNonce,written,knownBits.words[0])) {
                executeFault(written);
                return true; // never forward this committed-page ACK to the controller
            }
#endif
            labota::WindowBits missing=queryMask&~knownBits;
            labota::WindowBits local=missing&cache.available(expectedOffset,expectedNonce);
            if(local && repairRound<3) {
                localRepairBlocks+=local.count();
                ++repairRound;queuedBlocks=local;queuedQuerySize=51+cache.geometry.bitmapBytes();nextCacheSend=millis()+10;
                return true; // repair locally before involving the controller
            }
        }
        uint8_t out[255];size_t count=encode(routeota::RELAY_CONTROLLER,inner,v.size,out);
        bool sent=count && LoRa_Utils::sendOtaFrame(out,count);if(!sent)++txErrors;else ++responses;
        traceHello(v,sent?"forward:up":"error:up");
        if(sent && inner[36]==0) {
            if(expectedOp==11)profile.prepare(millis(),proposedFast.lease);
            if(expectedOp==12)profile.requestReturn(millis());
            if(expectedOp==5 && address(expectedStation,target))stop();
            if((expectedOp==32 && stateProbeOnly) || expectedOp==35)stop();
            // This answer ended the session, and the previous relay repeats it now.
            if(!active && strcmp(previousHop,controller))holdService();
        }
    } else {
        ++wrongPhase;
        traceHello(v,"ignore:route-or-session");
    }
    return true;
}
void setupWeb(AsyncWebServer* server) {
#if defined(RFOTA_DIAGNOSTICS) || defined(RFOTA_ROUTE_DIAGNOSTICS)
    server->on("/lab/ota/route",HTTP_GET,[](AsyncWebServerRequest* r){
        if(!authenticated(r))return;
        JsonDocument d;d["role"]=role;d["active"]=active.load();d["controller"]=controller;d["target"]=target;d["via"]=via;
        d["requests_forwarded"]=requests.load();d["responses_forwarded"]=responses.load();d["bad_tags"]=badTags.load();
        d["wrong_phase"]=wrongPhase.load();d["tx_errors"]=txErrors.load();d["profile"]=reportedProfile.load();d["paused"]=paused.load();
        d["cached_blocks"]=cachedBlocks.load();d["cache_sends"]=cacheHits.load();
        d["local_repair_blocks"]=localRepairBlocks.load();
        d["profile_rejections"]=profileRejections.load();
        d["boot_id"]=bootId;d["uptime_ms"]=millis();
        auto tx=LoRa_Utils::otaTxStats();d["window_geometry"]=2;d["max_chunk"]=routeota::CHUNK;d["tx_frames"]=tx.frames;d["tx_bytes"]=tx.bytes;
        d["tx_airtime_us"]=tx.airtimeUs;d["tx_errors_radio"]=tx.errors;
#ifdef RFOTA_ROUTE_DIAGNOSTICS
        d["fault_mode"]=faultMode;d["fault_base"]=faultBase;d["fault_value"]=faultValue;
        d["armed_fault_mode"]=fault.mode;d["armed_fault_base"]=fault.base;d["fault_forwarded"]=fault.forwarded;
        d["fault_arms"]=faultArms;d["fault_attempts"]=faultAttempts;d["fault_storage_errors"]=faultStorageErrors;
#endif
        esp_app_desc_t desc;
        if(esp_ota_get_partition_description(esp_ota_get_running_partition(),&desc)==ESP_OK) {
            char hex[65]{};for(int i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",desc.app_elf_sha256[i]);
            d["elf_sha256"]=hex;
        }
        String body;JSON_TEXT::serialize(d,body);r->send(200,"application/json",body);
    });
    server->on("/lab/ota/pause",HTTP_POST,[](AsyncWebServerRequest* r){
        if(!authenticated(r))return;
        if(busy()) {r->send(409);return;}
        if(!r->hasParam("paused",true)) {r->send(400);return;}
        paused=r->getParam("paused",true)->value()=="1";
        r->send(200,"text/plain",paused?"Paused":"Forwarding enabled");
    });
    server->on("/lab/ota/config-backup",HTTP_GET,[](AsyncWebServerRequest* r){
        if(!authenticated(r))return;
        r->send(SPIFFS,"/igate_conf.json","application/json");
    });
    server->on("/lab/ota/route",HTTP_POST,[](AsyncWebServerRequest* r){
        if(!authenticated(r))return;
        if(busy()||RF_OTA::busy()) {r->send(409,"text/plain","OTA session active");return;}
        if(!r->hasParam("controller",true)||!r->hasParam("target",true)||!r->hasParam("key",true)) {r->send(400);return;}
        auto src=r->getParam("controller",true)->value(),dst=r->getParam("target",true)->value(),k=r->getParam("key",true)->value();
        if(!save(ROLE_RELAY,src.c_str(),dst.c_str(),Config.callsign.c_str(),k.c_str())) {r->send(400);return;}
        if(r->hasParam("bench_profile",true) && r->getParam("bench_profile",true)->value()=="1") {
            Config.loramodule.rxFreq=Config.loramodule.txFreq=434100000;
            Config.loramodule.rxSignalBandwidth=Config.loramodule.txSignalBandwidth=125000;
            Config.loramodule.rxSpreadingFactor=Config.loramodule.txSpreadingFactor=12;
            Config.loramodule.rxCodingRate4=Config.loramodule.txCodingRate4=5;Config.loramodule.power=2;Config.digi.ecoMode=0;
            if(!Config.writeFile()) {r->send(500);return;}
        }
        r->send(200,"text/plain","Relay configured; rebooting");rebootAt=millis()+700;
    });
    server->on("/lab/ota/config-restore",HTTP_POST,[](AsyncWebServerRequest* r){
        if(!authenticated(r))return;
        if(busy()||RF_OTA::busy()) {r->send(409);return;}
        if(!r->hasParam("json",true)) {r->send(400);return;}
        String raw=r->getParam("json",true)->value();JsonDocument d;
        if(deserializeJson(d,raw)||String(d["callsign"]|"")!=Config.callsign) {r->send(400);return;}
        File f=SPIFFS.open("/igate_conf.restore","w");
        bool ok=f && f.print(raw)==raw.length();f.close();
        if(!ok) {r->send(500);return;}
        if(SPIFFS.exists("/igate_conf.ota-previous"))SPIFFS.remove("/igate_conf.ota-previous");
        if(!SPIFFS.rename("/igate_conf.json","/igate_conf.ota-previous")) {r->send(500);return;}
        if(!SPIFFS.rename("/igate_conf.restore","/igate_conf.json")) {
            SPIFFS.rename("/igate_conf.ota-previous","/igate_conf.json");r->send(500);return;
        }
        Preferences p;if(p.begin("ota-route",false)) {p.clear();p.end();}
        r->send(200,"text/plain","Configuration restored; rebooting");rebootAt=millis()+700;
    });
#endif
}
}
#endif
