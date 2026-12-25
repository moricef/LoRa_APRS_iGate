#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace labota {
// Rebuilds an image from the running image and a stored patch.
//
// The patch is a detools sequential patch without compression (type and
// compression byte 0, final size, no data format section, then diff, extra and
// base adjustment triples), held in the page container of page_inflater.h.
//
// The operator's signature covers the base and the final image, not the patch:
// every length and position below is untrusted and checked before use. The
// caller then compares the SHA-256 of the result with the signed one.
//
// step() decodes one container record or completes at most one output page, so
// the caller can serve the radio between two calls. Nothing is durable: after
// a reset, start again from begin(); the stored patch does not change.
struct DeltaDecoder {
    static constexpr uint32_t PAGE=4096;
    static constexpr size_t MAX_DEFLATE=PAGE+64;
    enum Result {MORE,DONE,FAILED};
    struct Io {
        // Container bytes, then running image bytes: false on any read error.
        virtual bool readPatch(uint32_t offset,uint8_t* out,size_t n)=0;
        virtual bool readBase(uint32_t offset,uint8_t* out,size_t n)=0;
        // offset is a multiple of PAGE; n is PAGE except for the last page.
        virtual bool writePage(uint32_t offset,const uint8_t* data,size_t n)=0;
        // Bytes produced, or SIZE_MAX unless all n input bytes were one deflate stream.
        virtual size_t inflate(uint8_t* out,size_t capacity,const uint8_t* in,size_t n)=0;
        virtual ~Io()=default;
    };

    bool begin(Io& device,uint32_t patchBytes,uint32_t baseBytes,uint32_t imageBytes) {
        io=&device;patchSize=patchBytes;baseSize=baseBytes;imageSize=imageBytes;
        patchAt=0;inAt=inLength=0;written=0;outLength=0;basePos=0;remaining=0;
        value=0;shift=0;state=HEADER;result=MORE;
        if(!patchBytes || !baseBytes || !imageBytes || baseBytes>MAX_IMAGE || imageBytes>MAX_IMAGE)result=FAILED;
        return result==MORE;
    }
    uint32_t progress() const {return written;}
    Result step() {
        if(result!=MORE)return result;
        if(inAt==inLength) {
            // No patch byte left: only a complete image may end here.
            if(patchAt==patchSize)return result=finished()?DONE:FAILED;
            return nextRecord()?MORE:result=FAILED;
        }
        while(inAt<inLength) {
            if(state==DIFF || state==EXTRA) {
                if(!copy())return result=FAILED;
                if(outLength==PAGE || written+outLength==imageSize) {
                    if(!io->writePage(written,out,outLength))return result=FAILED;
                    written+=uint32_t(outLength);outLength=0;
                    return MORE;
                }
            } else if(!number(in[inAt++]))return result=FAILED;
        }
        return MORE;
    }

private:
    static constexpr uint32_t MAX_IMAGE=0x800000;
    enum State:uint8_t {HEADER,FINAL_SIZE,DATA_FORMAT,DIFF_SIZE,DIFF,EXTRA_SIZE,EXTRA,ADJUSTMENT};
    Io* io=nullptr;
    uint32_t patchSize=0,baseSize=0,imageSize=0;
    uint32_t patchAt=0;             // container bytes read
    size_t inAt=0,inLength=0;       // current patch page
    uint32_t written=0;size_t outLength=0;
    int64_t basePos=0;uint32_t remaining=0;
    uint32_t value=0;uint8_t shift=0;bool negative=false;
    State state=HEADER;Result result=FAILED;
    uint8_t record[MAX_DEFLATE],in[PAGE],out[PAGE];

    uint32_t produced() const {return written+uint32_t(outLength);}
    // The last adjustment closes the patch: the next number would be a diff size.
    bool finished() const {return written==imageSize && !outLength && state==DIFF_SIZE && !shift;}
    bool nextRecord() {
        if(inLength && inLength!=PAGE)return false;     // only the last page may be short
        uint8_t head[2];
        if(patchSize-patchAt<2 || !io->readPatch(patchAt,head,2))return false;
        const uint32_t length=(uint32_t(head[0])<<8)|head[1];
        if(!length || length>MAX_DEFLATE || length>patchSize-patchAt-2 || !io->readPatch(patchAt+2,record,length))return false;
        const size_t n=io->inflate(in,PAGE,record,length);
        if(!n || n>PAGE)return false;
        patchAt+=2+length;inLength=n;inAt=0;
        return true;
    }
    bool copy() {
        const size_t n=std::min<size_t>({size_t(remaining),inLength-inAt,PAGE-outLength});
        uint8_t* to=out+outLength;
        if(state==DIFF) {
            if(basePos<0 || basePos>int64_t(baseSize) || n>baseSize-uint32_t(basePos) || !io->readBase(uint32_t(basePos),to,n))return false;
            for(size_t i=0;i<n;++i)to[i]=uint8_t(to[i]+in[inAt+i]);
            basePos+=int64_t(n);
        } else std::copy(in+inAt,in+inAt+n,to);
        inAt+=n;outLength+=n;remaining-=uint32_t(n);
        if(!remaining)state=state==DIFF?EXTRA_SIZE:ADJUSTMENT;
        return true;
    }
    // One byte of a detools integer: 6 bits and the sign, then 7 bits each.
    bool number(uint8_t c) {
        if(state==HEADER) {state=FINAL_SIZE;return c==0;}
        if(!shift) {value=c&0x3f;negative=c&0x40;shift=6;}
        else {
            if(shift>20)return false;                   // at most 27 bits
            value|=uint32_t(c&0x7f)<<shift;shift+=7;
        }
        if(c&0x80)return true;
        shift=0;
        if(state==ADJUSTMENT) {
            basePos+=negative?-int64_t(value):int64_t(value);
            state=DIFF_SIZE;
            return basePos>=0 && basePos<=int64_t(baseSize);
        }
        if(negative && value)return false;
        if(state==FINAL_SIZE) {state=DATA_FORMAT;return value==imageSize;}
        if(state==DATA_FORMAT) {state=DIFF_SIZE;return value==0;}
        if(value>imageSize-produced())return false;
        remaining=value;
        if(state==DIFF_SIZE)state=value?DIFF:EXTRA_SIZE;
        else state=value?EXTRA:ADJUSTMENT;
        return true;
    }
};
}
