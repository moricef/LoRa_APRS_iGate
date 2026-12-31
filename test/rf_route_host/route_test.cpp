// CTRL - R1 - R2 - TGT: each station hears only its neighbours, and only on
// the profile it uses. R2 relays the orders of TGT and serves it an image.
#include <Arduino.h>
#include <openssl/hmac.h>
#include "stations.h"
#include "session.h"
#undef NDEBUG
#include <cassert>
uint32_t hostMillis=1000;
using Bytes=std::vector<uint8_t>;
static Station *air[3];
static std::vector<Bytes> controller; // inner frames received by the controller
static bool controllerFast=false;
static void name(uint8_t* p,const char* s) {memset(p,0,8);memcpy(p,s,strlen(s));}
static Bytes tagged(Bytes f) {
    Bytes m;for(char c:std::string("LORA-APRS-OTA-HOP1"))m.push_back(uint8_t(c));
    m.insert(m.end(),f.begin(),f.end());uint8_t key[32]{},d[32];unsigned n;
    HMAC(EVP_sha256(),key,32,m.data(),m.size(),d,&n);f.insert(f.end(),d,d+16);return f;
}
static Bytes order(const char* to,uint8_t op,uint8_t nonce,Bytes body={}) {
    Bytes b(35);memcpy(b.data(),"\x3c\xff\x7e\x02",4);b[4]=op;memset(&b[5],op==6?0:nonce,8);b[18]=uint8_t(body.size());
    name(&b[19],"CTRL");name(&b[27],to);b.insert(b.end(),body.begin(),body.end());b.insert(b.end(),16,0);return b;
}
static void settle() {
    for(bool moved=true;moved;) {
        moved=false;
        for(int i=0;i<3;i++) {
            auto out=std::move(air[i]->sent);air[i]->sent.clear();
            for(auto& s:out) {
                moved=true;
                if(i==0 && s.fast==controllerFast && s.frame[2]==0x7d && s.frame[4]==3)
                    controller.emplace_back(s.frame.begin()+13,s.frame.end()-16);
                for(int j:{i-1,i+1})if(j>=0 && j<3 && air[j]->fast==s.fast)air[j]->receive(s.frame.data(),s.frame.size());
            }
        }
    }
}
static void transmit(const Bytes& inner,bool spoil=false) {
    Bytes f(13);memcpy(f.data(),"\x3c\xff\x7d\x01\x00",5);name(&f[5],"CTRL");
    f.insert(f.end(),inner.begin(),inner.end());f=tagged(f);if(spoil)f.back()^=1;
    controller.clear();for(auto s:air)s->orders.clear();
    if(air[0]->fast==controllerFast)air[0]->receive(f.data(),f.size());
    settle();
}
static void pass(uint32_t ms) {for(uint32_t t=0;t<ms;t+=100) {hostMillis+=100;for(auto s:air)s->tick();settle();}}
static bool answered(uint8_t op,const char* from) {
    uint8_t n[8];name(n,from);
    return controller.size()==1 && controller[0][4]==128 && controller[0][35]==op && !memcmp(&controller[0][19],n,8);
}
int main() {
    auto *r1=station_R1(),*r2=station_R2(),*t=station_T();air[0]=r1;air[1]=r2;air[2]=t;
    assert(!r1->relay("R1","TGT","CTRL","R2"));assert(!r2->relay("R2","TGT","R1","TGT"));assert(!t->target("TGT","R2"));
    assert(!r1->behind() && r2->behind());
    uint8_t target[8],nonce[8],other[8];name(target,"TGT");memset(nonce,9,8);memset(other,5,8);

    // Sessions with the target, then with the serving relay.
    transmit(order("TGT",6,0));assert(answered(6,"TGT") && t->orders.size()==1 && r2->orders.empty());
    transmit(order("TGT",8,9));assert(answered(8,"TGT"));
    transmit(order("R2",6,0));assert(answered(6,"R2") && r2->orders.size()==1 && t->orders.empty());
    transmit(order("R2",8,5));assert(answered(8,"R2"));
    // The orders for R2 do not replace the target session it may serve.
    assert(r2->serves(target,nonce) && !r2->serves(target,other) && !r1->serves(target,nonce));
    transmit(order("R2",8,5),true);assert(controller.empty() && r2->orders.empty());
    transmit(order("OTHER",8,5));assert(controller.empty());
    transmit(order("R2",16,5,Bytes(100)));assert(controller.empty() && r2->orders.empty()); // no image towards a relay
    transmit(order("R2",42,5));assert(answered(42,"R2") && r2->orders.size()==1); // its depot inventory
    r2->orders.clear();

    // The whole route takes the transfer profile with the target.
    Bytes lease{2,0,60,0x19,0xe5,0xf5,0x20,0,7,0xa1,0x20,7,5,9};
    transmit(order("R2",11,5,lease));assert(controller.empty());pass(3000);assert(!r1->fast && !r2->fast);
    transmit(order("TGT",11,9,lease));assert(answered(11,"TGT"));
    t->fast=controllerFast=true;pass(3000);assert(r1->fast && r2->fast);
    transmit(order("R2",37,5,Bytes(65)));assert(answered(37,"R2") && r2->orders.size()==1);

    // Serving: R1 goes back to its own service, R2 stays with the target.
    controllerFast=false;
    for(int i=0;i<90;i++) {pass(1000);r2->keep();}
    assert(!r1->fast && !r1->busy() && r2->fast && r2->busy());

    // A signed report on the normal profile, through R1, which stays idle.
    auto report=[&] {
        Bytes b=order("CTRL",128,5,Bytes(20));name(&b[19],"R2");b[35]=38;
        assert(b.size()==71);controller.clear();r2->fast=false;r2->upstream(true);r2->send(b.data(),b.size());r2->upstream(false);settle();
    };
    report();assert(answered(38,"R2") && !r1->busy());

    // An order in the listening window, then the end of the serving.
    transmit(order("R2",39,5));assert(answered(39,"R2") && r2->orders.size()==1);
    r2->fast=true;r2->end();pass(1000);assert(!r2->fast && r2->busy());
    report();assert(answered(38,"R2"));
    t->fast=false;transmit(order("TGT",18,9));assert(answered(18,"TGT"));
    // Ending the session of R2 leaves the route open; that of the target closes it.
    transmit(order("R2",5,5));assert(answered(5,"R2") && r1->busy());
    transmit(order("TGT",5,9));assert(answered(5,"TGT") && !r1->busy() && !r2->busy());

    // A target heard by the controller's own relay: R1 serves, no relay before it.
    assert(!r1->relay("R1","R2","","")) ;assert(!r2->target("R2","R1"));assert(!r1->behind());
    name(target,"R2");transmit(order("R2",8,9));assert(r1->serves(target,nonce) && answered(8,"R2"));
    // A role that could not be erased from the settings is not reported as
    // removed: it would come back at the next boot.
    transmit(order("R2",5,9));pass(1000);
    char text[72];assert(r1->off(true));r1->describe(text,sizeof text);assert(strstr(text,"ROUTE RELAY"));
    assert(!r1->off(false));r1->describe(text,sizeof text);assert(!strstr(text,"RELAY"));
    puts("routes: sessions, serving relay, reports and orders through a relay chain");
}
