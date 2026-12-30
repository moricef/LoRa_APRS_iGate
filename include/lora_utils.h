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

#ifndef LORA_UTILS_H_
#define LORA_UTILS_H_

#include <Arduino.h>
#include <vector>
#include "native_aprs.h"
#include "ota_radio_profile.h"


namespace LoRa_Utils {
    struct OtaTxStats { uint32_t frames=0,errors=0,bytes=0; uint64_t airtimeUs=0; };
    OtaTxStats otaTxStats();

    struct RxtRxContext {
        bool valid;
        int rssi;
        float snr;
        int fo;
        unsigned long completedAt;
        NATIVE_APRS::RxtState nativeRxt;
    };

    struct RxtHopMetric {
        String fromNode; // The node that transmitted (e.g., N7AIL-15 or previous digi)
        String toNode;   // The digi that received and reported (e.g., SOMTNX, TSRXAX)
        bool hasData;    // false = this hop exists in the path but no RXT-enabled
                         // digi measured it (caller should print "NA", not the
                         // fields below, which are meaningless when false)
        int rssi;
        float snr;
        int fo;
        unsigned long tth; // ms -- unsigned long (not int) so slow SF/BW configs
                            // (e.g. SF12, ~2000-3000 ms packet frames) can't overflow
        char rawTuple[6] = {0}; // Exact five-byte RXT v2 tuple, NUL-terminated;
                                // empty for an uninstrumented hop.
    };

    struct RxtDashboardEntry {
        String rxTime;
        uint32_t receivedAtMillis;
        String packet;
        String rawTuples;
        int localRssi;
        float localSnr;
        int localFo;
        std::vector<RxtHopMetric> hops;
    };
    int     validPower(int requested);
    bool    validFrequency(long hertz);     // range of the board's radio chip
    void    setup();
    RxtRxContext captureRxtRxContext();
    bool    takeCrcError(RxtRxContext& context);
    String  formatCrcError(const RxtRxContext& context);
    bool    isReceiving();
    bool    setOtaFastProfile(bool fast);
    bool    otaProfileSupported(const labota::RadioProfile& profile);
    bool    configureOtaFastProfile(const labota::RadioProfile& profile,bool custom);
    bool    setBridgeProfile(const labota::RadioProfile& profile);
    labota::RadioProfile otaServiceProfile();
    bool    readOtaProfile(labota::RadioProfile& profile);
    bool    setRendezvousProfile(const labota::RadioProfile& profile,bool enabled);
    bool    sendOtaFrame(const uint8_t* frame,size_t size,bool channelAccess=false);
    // Transmission test: tune, send frames without channel access, then listen again.
    bool    beginTestBurst(uint32_t frequencyHz,uint32_t bandwidthHz,uint8_t sf,uint8_t codingRate); // frequency 0: service setting
    bool    sendTestFrame(const uint8_t* frame,size_t size);
    void    endTestBurst();
    // Frequency calibration (see freq_cal.h): frames at low power, SF12 125 kHz CR 4/5.
    bool    beginCalibration(uint32_t frequencyHz);
    bool    sendCalibrationFrame(const uint8_t* frame,size_t size);
    void    endCalibration();
    uint32_t otaTimeOnAirMs(size_t size); // on the radio profile applied now
    bool    sendNewPacket(const String& newPacket, const RxtRxContext* rxtContext = nullptr, bool deferIfBusy = false);
    String  receivePacketFromSleep();
    String  receivePacket(String* jsonPacket = nullptr);
    String  stripRxtTrailer(const String& packet, String* outTuple = nullptr);
    String  getLastRxtField();
    std::vector<RxtHopMetric> getDecodedRxtMetrics(const String& packet);
    void    changeFreqTx();
    void    changeFreqRx();
    void    wakeRadio();
    void    sleepRadio();
#ifdef LACF_RF_TEST
    void    transmitRawForTest(const uint8_t* data, size_t size);
#endif

}

#endif
