/* Copyright (C) 2026 Ricardo Guzman - CA2RXU
 *
 * This file is part of LoRa APRS iGate.
 *
 * LoRa APRS iGate is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * LoRa APRS iGate is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with LoRa APRS iGate. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef STATION_UTILS_H_
#define STATION_UTILS_H_


#include <Arduino.h>
#include <cstdint>
#include <vector>
#include "aprs_return_route.h"


struct LastHeardStation {
    uint32_t    lastHeardTime;
    String      station;
    String      returnPath;
    bool        returnPathKnown;
    APRS_RETURN_ROUTE::Observations observedPaths;

    LastHeardStation(uint32_t heardTime, const String& stationCallsign,
                     const String& learnedPath = "", bool pathKnown = false)
        : lastHeardTime(heardTime), station(stationCallsign),
          returnPath(learnedPath), returnPathKnown(pathKnown) {}
};

namespace STATION_Utils {

    constexpr uint8_t DEDUP_DIGI = 1U << 0;
    constexpr uint8_t DEDUP_RETURN_ROUTE = 1U << 1;

    std::vector<String> loadCallsignList(const String& list);
    void loadBlacklistAndManagers();
    bool isBlacklisted(const String& callsign);
    bool isManager(const String& callsign);
    bool checkObjectTime(const String& packet);
    void deleteNotHeard();
    void updateLastHeard(const String& station);
    bool wasHeard(const String& station);
    void learnReturnPath(const String& station, const String& packet);
    void observeReturnPath(const String& packet);
    bool getReturnPath(const String& station, String& path);
    String localReplyHeader(const String& source, const String& recipient, bool thirdParty);
    bool claimPacketDestination(const String& station, const String& information,
                                uint8_t destination, const String& aprsDestination);
    void processOutputPacketBufferUltraEcoMode();
    bool outputPacketBufferEmpty();
    void processOutputPacketBuffer();
    // eligibleForRxt defaults to false: RXT must only ever be attached to a
    // packet that is genuinely relaying a frame just received by this
    // station's own LoRa receiver. Every other origin (self-beacon,
    // telemetry, APRS-IS-to-RF conversion, local TNC client traffic, query/
    // command responses) is self-generated content with no real RF
    // reception behind it, and must stay false -- the single known-safe
    // call site (digi_utils.cpp's genuine digipeat relay) is the only one
    // that should ever pass true explicitly.
    // pauseAfterMs keeps the queue silent after this packet, so that relays can
    // repeat it, while the main loop keeps running.
    void addToOutputPacketBuffer(const String& packet, bool flag = false, bool eligibleForRxt = false, uint32_t pauseAfterMs = 0);

}

#endif
