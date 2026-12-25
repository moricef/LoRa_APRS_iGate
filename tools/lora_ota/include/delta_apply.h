#pragma once
#include <memory>
#include <new>
#include "delta_decoder.h"

namespace labota {
// Applies a stored patch in short steps, so that the caller keeps serving the
// radio. Nothing here selects a boot partition: DONE only means that verify()
// recognised the signed image. After a reset or stop(), apply again from the
// start; the stored patch and the running image do not change.
struct DeltaTarget : DeltaDecoder::Io {
    virtual bool verify()=0; // SHA-256 of the result against the signed one
};
class DeltaApply {
public:
    enum State:uint8_t {IDLE=0,RUNNING=1,DONE=2,FAILED=3};
    State state=IDLE;
    uint32_t patchBytes=0,imageBytes=0;
    // The decoder (12 KB) is allocated only while a patch is applied.
    bool begin(DeltaTarget& device,uint32_t patch,uint32_t base,uint32_t image) {
        stop();
        decoder.reset(new (std::nothrow) DeltaDecoder);
        if(!decoder || !decoder->begin(device,patch,base,image)) {decoder.reset();return false;}
        target=&device;patchBytes=patch;imageBytes=image;state=RUNNING;return true;
    }
    uint32_t progress() const {return decoder?decoder->progress():state==DONE?imageBytes:0;}
    // One decoder step: at most one page written. True when the state changed.
    bool step() {
        if(state!=RUNNING)return false;
        const auto r=decoder->step();
        if(r==DeltaDecoder::MORE)return false;
        decoder.reset();
        state=r==DeltaDecoder::DONE && target->verify()?DONE:FAILED;
        return true;
    }
    void stop() {decoder.reset();state=IDLE;patchBytes=imageBytes=0;}
private:
    std::unique_ptr<DeltaDecoder> decoder;
    DeltaTarget* target=nullptr;
};
}
