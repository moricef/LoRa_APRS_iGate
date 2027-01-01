#ifndef OTA_POWER_H_
#define OTA_POWER_H_

#include <algorithm>
#include <cstdint>

// An OTA radio profile gives one power for all stations of the route, as set
// on a chip without amplifier. Behind a power amplifier the same value means
// about 12 dB more and can exceed the board's limit: such a station accepts
// the profile, and never transmits above its own configured power.
namespace OTA_POWER {

inline int8_t applied(int8_t requested, int8_t configured, bool amplified) {
    return amplified ? std::min(requested, configured) : requested;
}

} // namespace OTA_POWER

#endif
