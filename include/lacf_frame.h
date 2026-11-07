#ifndef LACF_FRAME_H_
#define LACF_FRAME_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "native_aprs.h"

// Experimental LACF frame (K6ATV spec 11, v2.0.0, commit 6f64cf40), RF test only.
// The codec needs about 10 KB of stack, more than the 8 KB Arduino loop task,
// so on the ESP32 every call runs in one dedicated task and the caller waits.
namespace LACF {

    constexpr size_t MAX_FRAME = 255;
    constexpr uint8_t MAX_TUPLE_INDEX = 6;      // mask bits 0 to 6

    struct Info {
        int kind = 0;
        int cc = 0;                             // 0 PPM, 1 raw, as the reference reports it
        int version = 0;
        size_t payloadLength = 0;
    };

    bool start();                               // false: every call below refuses
    // Experimental v2 receiver owns all four kinds of 3C FF 02; old draft 0 is incompatible.
    bool isFrame(const uint8_t* data, size_t size);

    // Returns the TNC2 length, or a negative reason for reason().
    int decode(const uint8_t* data, size_t size, std::string& tnc2,
               std::vector<NATIVE_APRS::RxtTuple>& tuples, Info* info = nullptr);
    const char* reason(int code);

    // False for a WIDEn-N with N above n, which must not be sent in any form.
    bool pathAllowed(const std::string& tnc2);

    // New frame from text. dropped reports tuples beyond index 6.
    bool encode(const std::string& tnc2, const std::vector<NATIVE_APRS::RxtTuple>& tuples,
                std::vector<uint8_t>& out, size_t* dropped = nullptr);
    // Relay: path from tnc2 and the given tuples; position and content copied.
    bool rewrite(const std::vector<uint8_t>& received, const std::string& tnc2,
                 const std::vector<NATIVE_APRS::RxtTuple>& tuples,
                 std::vector<uint8_t>& out, size_t* dropped = nullptr);

    std::string hex(const uint8_t* data, size_t size);
    size_t stackUnusedBytes();                  // 0 when unknown
}

#endif
