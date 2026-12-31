#ifndef REPLY_PAUSE_H_
#define REPLY_PAUSE_H_

#include <algorithm>
#include <cstdint>
#include <string>

// Time to leave between the ACK of a command and its answer. The relays of the
// return path repeat the ACK at that moment: an answer sent meanwhile is lost
// for them, while the ACK gets through.
namespace REPLY_PAUSE {

constexpr uint32_t kMarginMs = 1500;    // relay decoding and channel access

// header: "SOURCE>APLRG1[,RELAY...]" as built for the answer.
// Relays beyond the second no longer reach this station.
inline uint32_t afterAck(const std::string& header, uint32_t ackAirtimeMs) {
    const unsigned hops = std::min<unsigned>(2, std::count(header.begin(), header.end(), ','));
    return hops == 0 ? 0 : hops * (ackAirtimeMs + kMarginMs);
}

} // namespace REPLY_PAUSE

#endif
