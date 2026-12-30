#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
class AsyncWebServer;
namespace RF_ROUTE {
#ifdef ENABLE_RF_ROUTE
void recoverConfiguration();
void begin();
void tick();
bool busy();
// Own APRS frames wait while the relays repeat the answer that ended a session.
void holdService();
bool serviceHeld();
void stopTransfer();
bool handle(const uint8_t*,size_t);
// Serving the target of this relay route: the controller's orders to the target
// go through this station, the image comes from its own flash.
bool behindRelays(); // the controller reaches this relay through another one
void sendUpstream(bool on); // frames of this station go to the controller by the route
bool servesTarget(const uint8_t target[8],const uint8_t nonce[8]);
bool onTransferProfile();
void keepServing(); // the route and its profile outlive the page loop
void endServing();  // back to the normal profile, route still open
bool requiresRelay();
bool routedReply();
size_t wrapReply(const uint8_t*,size_t,uint8_t*);
bool configureTarget(const char* controller,const char* relay,const char* encodedKey);
// Network route key, installed locally with the station secret (43 Base64URL characters).
bool networkKeyConfigured();
// See REMOTE_AUTH::keyFingerprint(): 6 hex digits and NUL; false without a route key.
bool networkKeyFingerprint(char out[7]);
// Installs the network route key and, when a relay or target route is
// configured, the same key in that route, so one key is in effect.
// nullptr on success, otherwise the reason. Refused during an update.
const char* replaceNetworkKey(const char* encodedKey);
bool clearNetworkKey();
// Route set by a signed RF command; nullptr on success, otherwise the reply text.
// previous/next empty or null: the controller and the target themselves.
const char* setRadioRelay(const char* controller,const char* target,const char* previous=nullptr,const char* next=nullptr);
const char* setRadioTarget(const char* controller,const char* relay);
const char* clearRadioRoute();
void describeRoute(char* out,size_t size);
void setupWeb(AsyncWebServer*);
#else
inline void recoverConfiguration() {}
inline void begin() {}
inline void tick() {}
inline bool busy() {return false;}
inline void holdService() {}
inline bool serviceHeld() {return false;}
inline void stopTransfer() {}
inline bool handle(const uint8_t*,size_t) {return false;}
inline bool behindRelays() {return false;}
inline void sendUpstream(bool) {}
inline bool servesTarget(const uint8_t*,const uint8_t*) {return false;}
inline bool onTransferProfile() {return false;}
inline void keepServing() {}
inline void endServing() {}
inline bool requiresRelay() {return false;}
inline bool routedReply() {return false;}
inline size_t wrapReply(const uint8_t*,size_t,uint8_t*) {return 0;}
inline bool configureTarget(const char*,const char*,const char*) {return false;}
inline bool networkKeyConfigured() {return false;}
inline bool networkKeyFingerprint(char*) {return false;}
inline const char* replaceNetworkKey(const char*) {return "Radio update routes are not supported by this firmware";}
inline bool clearNetworkKey() {return false;}
inline const char* setRadioRelay(const char*,const char*,const char* =nullptr,const char* =nullptr) {return "OTA ROUTE UNSUPPORTED";}
inline const char* setRadioTarget(const char*,const char*) {return "OTA ROUTE UNSUPPORTED";}
inline const char* clearRadioRoute() {return "OTA ROUTE UNSUPPORTED";}
inline void describeRoute(char* out,size_t size) {if(size)snprintf(out,size,"ROUTE UNSUPPORTED");}
inline void setupWeb(AsyncWebServer*) {}
#endif
}
