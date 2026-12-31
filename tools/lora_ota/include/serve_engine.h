#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "serve_source.h"

// Serving side of a transfer: this station sends the image it runs to a
// target whose controller has already sent the signed manifest and named this
// station in SERVE_SOURCE. Same page loop as Graywolf's transferImage: 4 KB
// pages of 32 blocks of 128 bytes, a bitmap query per page, repairs, then
// WINDOW_FINISH (the target checks the SHA-256) and RETURN_NORMAL.
// Frames carry no tag: the target accepts them only from the authorised
// source in the current session. One frame is sent per tick.
namespace labota {
struct ServeIo {
    virtual ~ServeIo()=default;
    virtual bool read(uint32_t offset,uint8_t* out,size_t size)=0;
    virtual bool send(const uint8_t* frame,size_t size)=0;
};

struct ServeEngine {
    enum State : uint8_t {IDLE,SENDING,QUERYING,FINISHING,RETURNING,DONE,FAILED};
    enum Failure : uint8_t {NONE,READ,SEND,NO_REPLY,BAD_REPLY,REPAIRS,FINISH_REFUSED,STOPPED};
    static constexpr unsigned QUERY_TRIES=2,FINISH_TRIES=4,RETURN_TRIES=2,PAGE_ATTEMPTS=16;
    static constexpr uint8_t ACK_OP=128;
    // Every third committed page, stay in reception for a moment: the
    // controller hears the target's answer and sends its orders right then.
    static constexpr unsigned LISTEN_EVERY=3;
    static constexpr uint32_t LISTEN_MS=400;
    // A radio that refuses to transmit (error, amplifier too hot) is tried
    // again, within the 60 s the target keeps its session.
    static constexpr uint32_t SEND_RETRY_MS=500,SEND_PATIENCE_MS=45000;

    State state=IDLE;
    Failure failure=NONE;
    uint8_t self[8]{},target[8]{},nonce[8]{};
    uint32_t total=0,position=0,length=0,mask=0,missing=0,lastWritten=0;
    uint32_t timeoutMs=20000,waitUntil=0,repairs=0;
    unsigned nextIndex=0,attempt=0,tries=0,sinceListen=0;
    uint32_t listenUntil=0;
    bool listenPending=false,listening=false;
    bool waiting=false,stopping=false;
    bool refused=false;uint32_t refusedSince=0,retryAt=0;

    // start: the durable offset the target reported for this manifest.
    bool begin(const uint8_t ownAddress[8],const uint8_t targetAddress[8],const uint8_t sessionNonce[8],
               uint32_t imageSize,uint32_t start,uint32_t replyTimeoutMs) {
        static const uint8_t zero[8]{};
        if(state!=IDLE && state!=DONE && state!=FAILED)return false;
        if(!imageSize || start>imageSize || (start!=imageSize && start%PAGE_BYTES) ||
           !ownAddress[0] || !targetAddress[0] || !memcmp(sessionNonce,zero,8) || !replyTimeoutMs)return false;
        memcpy(self,ownAddress,8);memcpy(target,targetAddress,8);memcpy(nonce,sessionNonce,8);
        total=imageSize;position=start;timeoutMs=replyTimeoutMs;repairs=0;failure=NONE;stopping=false;
        sinceListen=0;listenPending=listening=false;refused=false;
        if(position==total)enter(FINISHING);else openPage();
        return true;
    }
    // Controller order or local session end: tell the target to leave the
    // transfer profile, then end as STOPPED. Its durable progress is kept.
    void stop() {
        if(!active() || stopping)return;
        stopping=true;
        if(state==RETURNING)return;
        enter(RETURNING);
    }
    bool active() const {return state!=IDLE && state!=DONE && state!=FAILED;}

    void tick(uint32_t now,ServeIo& io) {
        if(refused && int32_t(now-retryAt)<0)return;
        if(listenPending) {listenPending=false;listening=true;listenUntil=now+LISTEN_MS;return;}
        if(listening) {
            if(int32_t(now-listenUntil)<0)return;
            listening=false;
        }
        if(state==SENDING) {
            while(nextIndex<32 && !(missing&(uint32_t(1)<<nextIndex)))++nextIndex;
            if(nextIndex<32) {
                uint32_t offset=position+nextIndex*WINDOW_CHUNK;
                uint32_t size=std::min(WINDOW_CHUNK,position+length-offset);
                uint8_t block[WINDOW_CHUNK];
                if(!io.read(offset,block,size)) {fail(READ);return;}
                if(!sendFrame(io,WINDOW_DATA,offset,block,size)) {sendRefused(now);return;}
                refused=false;++nextIndex;return;
            }
            enter(QUERYING);return;
        }
        if(!waiting) {
            if(state==QUERYING) {
                uint8_t body[4];put32(body,mask);
                if(!sendFrame(io,WINDOW_QUERY,position,body,4)) {sendRefused(now);return;}
            } else if(state==FINISHING) {
                if(!sendFrame(io,WINDOW_FINISH,total,nullptr,0)) {sendRefused(now);return;}
            } else if(state==RETURNING) {
                if(!sendFrame(io,SERVED_RETURN_NORMAL,0,nullptr,0)) {sendRefused(now);return;}
            } else return;
            refused=false;waiting=true;++tries;waitUntil=now+timeoutMs;return;
        }
        if(int32_t(now-waitUntil)<0)return;
        waiting=false;
        unsigned limit=state==QUERYING?QUERY_TRIES:state==FINISHING?FINISH_TRIES:RETURN_TRIES;
        if(tries<limit)return; // resend on the next tick
        if(state==RETURNING)finishReturn(); // the target's profile lease expires on its own
        else fail(NO_REPLY);
    }

    // A reply from the target: ACK addressed to this station in this session.
    void reply(const uint8_t* f,size_t n) {
        if(!waiting || n<57 || memcmp(f,"\x3c\xff\x7e\x02",4) || f[4]!=ACK_OP ||
           memcmp(f+5,nonce,8) || memcmp(f+19,target,8) || memcmp(f+27,self,8))return;
        uint8_t op=f[35],status=f[36];uint32_t offset=get32(f+13),written=get32(f+37);
        if(state==QUERYING && op==WINDOW_QUERY && offset==position) {
            if(n<61) {fail(BAD_REPLY);return;}
            uint32_t bitmap=get32(f+41);
            if(status!=OK || (bitmap&~mask) || written>total) {fail(BAD_REPLY);return;}
            waiting=false;lastWritten=written;
            if(bitmap==mask && written==position+length) {
                position+=length;
                if(++sinceListen>=LISTEN_EVERY) {sinceListen=0;listenPending=true;}
                if(position==total)enter(FINISHING);else openPage();
                return;
            }
            missing=mask&~bitmap;
            if(!missing) {fail(BAD_REPLY);return;} // complete bitmap without a durable commit
            if(++attempt>=PAGE_ATTEMPTS) {fail(REPAIRS);return;}
            repairs+=__builtin_popcount(missing);
            state=SENDING;nextIndex=0;
        } else if(state==FINISHING && op==WINDOW_FINISH && offset==total) {
            waiting=false;
            if(status!=OK || written!=total) {fail(FINISH_REFUSED);return;}
            enter(RETURNING);
        } else if(state==RETURNING && op==SERVED_RETURN_NORMAL) {
            waiting=false;finishReturn();
        }
    }

private:
    void openPage() {
        length=std::min(PAGE_BYTES,total-position);
        unsigned count=(length+WINDOW_CHUNK-1)/WINDOW_CHUNK;
        mask=count>=32?UINT32_MAX:(uint32_t(1)<<count)-1;
        missing=mask;attempt=0;nextIndex=0;state=SENDING;waiting=false;tries=0;
    }
    void enter(State next) {state=next;waiting=false;tries=0;}
    void finishReturn() {if(stopping)fail(STOPPED);else state=DONE;}
    void sendRefused(uint32_t now) {
        if(!refused) {refused=true;refusedSince=now;}
        if(uint32_t(now-refusedSince)>=SEND_PATIENCE_MS) {fail(SEND);return;}
        retryAt=now+SEND_RETRY_MS;
    }
    void fail(Failure why) {failure=why;state=FAILED;waiting=false;}
    bool sendFrame(ServeIo& io,uint8_t op,uint32_t offset,const uint8_t* body,size_t size) {
        uint8_t f[255]{};
        memcpy(f,"\x3c\xff\x7e\x02",4);f[4]=op;memcpy(f+5,nonce,8);put32(f+13,offset);
        f[17]=uint8_t(size>>8);f[18]=uint8_t(size);memcpy(f+19,self,8);memcpy(f+27,target,8);
        if(size)memcpy(f+35,body,size);
        return io.send(f,51+size); // last 16 bytes: no tag
    }
};
}
