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

#include <APRSPacketLib.h>
#include <RadioLib.h>
#include <vector>
#include "ota_power.h"
#include "configuration.h"
#include "network_manager.h"
#include "aprs_is_utils.h"
#include "station_utils.h"
#include "digi_utils.h"
#include "packet_dedup.h"
#include "board_pinout.h"
#include "syslog_utils.h"
#include "map_utils.h"
#include "ntp_utils.h"
#include "sd_utils.h"
#include "rxt_protocol.h"
#include "native_aprs.h"
#include "lora_frame_type.h"
#include "rf_ota.h"
#include "rf_test.h"
#include "freq_cal.h"
#include "rf_route.h"
#include "remote_config.h"
#include "lacf_frame.h"
#include "lacf_test.h"
#include "telemetry_utils.h"
#include "thermal_utils.h"
#include "display.h"
#include "utils.h"
#include "lora_utils.h"

extern Configuration    Config;
extern NetworkManager   *networkManager;
extern bool             packetIsBeacon;
extern bool             backupDigiMode;

extern std::vector<ReceivedPacket> receivedPackets;

//=================================================================
//Declare and initialize RXT Base-89 conversion parameters
//=================================================================
const int ASCII_OFFSET = 33; // Printable ASCII starting point ('!')
const int RXT_MAX_ALPHABET = 89; // total number of symbols available for RXT compression scheme

// --- RSSI Parameters (Linear) ---
const float RSSI_MIN = -130.0f;
const float RSSI_RES = 1.0f;

// SNR Parameters (Linear)
const float SNR_MIN = -24.0f;   // SF12 still decodes well below -9 dB
const float SNR_MAX = 20.0f;
const float SNR_RES = 0.5f;     // 89 steps cover -24 to +20 dB

// --- FO Parameters (Quadratic / Non-linear Symmetrical) ---
// Maps a base-89 char to a signed frequency offset in Hz (-2500 to +2500)
const float FO_MAX_Hz = 2500.0f;
const int   FO_CENTER_INDEX = 45; // Center of base -89 range

// --- TTH Parameters (Exponential) ---
// Maps to milliseconds using an exponential growth curve.
// TTH_SCALE is derived at runtime from the active modem's symbol time
// (see currentTthScale()), not fixed, so resolution stays proportional
// to symbol time regardless of the SF/BW an operator runs.
const float TTH_BASE = 1.08f;
const float TTH_SCALE_FACTOR = 10.0f; // tthScale = symbolTimeMs * TTH_SCALE_FACTOR

// --- RXT v2 identity ---
// Each tuple starts with the fingerprint of the relaying digi's callsign
// (RXT_Protocol::fingerprint), matched against the path when decoding. No
// whitelist of RXT-capable digis is needed (docs/RXT_V2.md).
//=================================================================
//=================================================================

bool operationDone      = true;
bool transmitFlag       = true;
String lastRxtField     = "";
NATIVE_APRS::RxtState lastNativeRxt;
bool crcErrorPending    = false;
LoRa_Utils::RxtRxContext lastCrcError = {false, 0, 0.0F, 0, 0};

#define DIFS_SLOTS      2       // Number of secuential CAD slots to consider a free channel to Tx
int  backoffMax         = 4;    // Max Backoff value (number of CAD slots to wait before Tx)

// RadioLib interrupt handler.
#if defined(ESP8266) || defined(ESP32)
IRAM_ATTR
#endif
void setFlag(void) {
    operationDone = true;
}

#ifdef HAS_SX1262
    SX1262 radio = new Module(RADIO_CS_PIN, RADIO_DIO1_PIN, RADIO_RST_PIN, RADIO_BUSY_PIN);
#endif
#ifdef HAS_SX1268
    #if defined(LIGHTGATEWAY_1_0) || defined(LIGHTGATEWAY_PLUS_1_0)
        SPIClass loraSPI(FSPI);
        SX1268 radio = new Module(RADIO_CS_PIN, RADIO_DIO1_PIN, RADIO_RST_PIN, RADIO_BUSY_PIN, loraSPI);
    #else
        SX1268 radio = new Module(RADIO_CS_PIN, RADIO_DIO1_PIN, RADIO_RST_PIN, RADIO_BUSY_PIN);
    #endif
#endif
#ifdef HAS_SX1278
    SX1278 radio = new Module(RADIO_CS_PIN, RADIO_BUSY_PIN, RADIO_RST_PIN);
#endif
#ifdef HAS_SX1276
    SX1276 radio = new Module(RADIO_CS_PIN, RADIO_BUSY_PIN, RADIO_RST_PIN);
#endif
#if defined(HAS_LLCC68)        //LLCC68 supports spreading factor only in range of 5-11!
    LLCC68 radio = new Module(RADIO_CS_PIN, RADIO_DIO1_PIN, RADIO_RST_PIN, RADIO_BUSY_PIN);
#endif

int rssi, freqOffset;
float snr;
unsigned long rxCompletedMillis = 0;  // High-resolution timestamp marking exact packet read completion
APRSPacket lastAprsPacket;


namespace LoRa_Utils {

    // Configured power brought into the range the radio chip accepts, so that a
    // value out of range never stops the radio setup. The value keeps the board
    // convention used in setup(): SX126x boards without a 1 W module add 2 dB.
    int validPower(int requested) {
        #if defined(HAS_SX1278) || defined(HAS_SX1276)
            int power = constrain(requested, 2, 20);        // PA_BOOST: below 2 dBm RadioLib switches to RFO, not wired on most modules
            if (power > 17 && power < 20) power = 17;       // PA_BOOST accepts only 2-17 or 20 dBm
            return power;
        #elif (defined(HAS_SX1268) || defined(HAS_SX1262)) && !defined(HAS_1W_LORA)
            return constrain(requested, -11, 20);           // the chip receives power + 2, within -9 to 22 dBm
        #elif defined(RADIO_MAX_POWER)
            return constrain(requested, -9, RADIO_MAX_POWER);
        #else
            return constrain(requested, -9, 22);            // SX126x / LLCC68 driving a 1 W module directly
        #endif
    }

    // Ranges checked by RadioLib: outside them radio.begin() fails.
    bool validFrequency(long hertz) {
        #if defined(HAS_SX1278)
            return hertz >= 137000000 && hertz <= 525000000;
        #elif defined(HAS_SX1276)
            return hertz >= 137000000 && hertz <= 1020000000;
        #elif defined(HAS_SX1268)
            return hertz >= 410000000 && hertz <= 810000000;
        #else
            return hertz >= 150000000 && hertz <= 960000000;    // SX1262, LLCC68
        #endif
    }

    // === RXT HELPERS ===
    // --- RSSI ENCODER/DECODER HELPER ---
    // RSSI Encoder (Physical dBm -> ASCII char)
    char encodeRSSI(float RSSI_dB) {
        float clamped = constrain(RSSI_dB, RSSI_MIN, RSSI_MIN + (RXT_MAX_ALPHABET * RSSI_RES));
        // y = mx + b for index: index = (rssi - min) / resolution
        int index = (int)round((clamped - RSSI_MIN) / RSSI_RES);
        return (char)(index + ASCII_OFFSET);
    }

    // RSSI Decoder (ASCII char -> Physical dBm)
    float decodeRSSI(char cRSSI) {
        int index = cRSSI - ASCII_OFFSET;
        return (index * RSSI_RES) + RSSI_MIN;
    }
   // --- SNR ENCODER/DECODER HELPER ---
    // SNR Encoder (Physical dB -> ASCII char)
    char encodeSNR(float SNR_dB) {
        float clamped = constrain(SNR_dB, SNR_MIN, SNR_MAX);
        // y = mx + b for index: index = (snr - min) / resolution
        int index = (int)round((clamped - SNR_MIN) / SNR_RES);
        return (char)(index + ASCII_OFFSET);
    }

    // SNR Decoder (ASCII char -> Physical dB)
    float decodeSNR(char cSNR) {
        int index = cSNR - ASCII_OFFSET;
        // y = mx + b: snr = (index * resolution) + min
        return (index * SNR_RES) + SNR_MIN;
    }

    // --- FREQUENCY OFFSET ENCODER/DECODER HELPER ---
    // FO Encoder: Hz -> ASCII. Carried as int end-to-end (matches the chip's
    // native integer FreqError reading; no fractional-Hz resolution to gain).
    char encodeFO(int FO_Hz) {
        float clamped = constrain((float)FO_Hz, -FO_MAX_Hz, FO_MAX_Hz);
        float normalized = clamped / FO_MAX_Hz;
        // Inverse of y = u * |u| * max is u = sign(y) * sqrt(|y| / max)
        float sign = (normalized >= 0) ? 1.0f : -1.0f;
        float u = sign * std::sqrt(std::fabs(normalized));
        int index = (int)round((u * FO_CENTER_INDEX) + FO_CENTER_INDEX);
        return (char)(constrain(index, 0, RXT_MAX_ALPHABET) + ASCII_OFFSET);
    }

    // FO Decoder: ASCII -> Hz
    int decodeFO(char cFO) {
        float normalized = ((float)(cFO - ASCII_OFFSET) - FO_CENTER_INDEX) / FO_CENTER_INDEX; // Range: -1.0 to +1.0
        return (int)((normalized * std::fabs(normalized)) * FO_MAX_Hz);
    }

    // --- TIME TO HOP ENCODER/DECODER HELPER ---
    // tthScale is passed in, derived per-call from the active modem's symbol
    // time (see currentTthScale() below), not a fixed constant.

    // Decoder: ASCII -> Milliseconds
    unsigned long decodeTTH(char cTTH, float tthScale) {
        float v_d = (float)(cTTH - ASCII_OFFSET);
        return (unsigned long)((std::pow(TTH_BASE, v_d) - 1.0f) * tthScale);
    }

    // Encoder: Milliseconds -> ASCII
    char encodeTTH(unsigned long TTH_ms, float tthScale) {
        float target = ((float)TTH_ms / tthScale) + 1.0f;
        if (target < 1.0f) target = 1.0f;
        // Inverse of y = (base^x - 1) * scale is x = log(y/scale + 1) / log(base) -> simplified via log base conversion
        float v_d = std::log(target) / std::log(TTH_BASE);
        int index = (int)round(v_d);
        return (char)(constrain(index, 0, RXT_MAX_ALPHABET) + ASCII_OFFSET);
    }

    // Derives tthScale (ms) from the live modem config: symbol time * TTH_SCALE_FACTOR.
    float currentTthScale() {
        float symbolTimeMs = pow(2, Config.loramodule.rxSpreadingFactor) / (Config.loramodule.rxSignalBandwidth / 1000.0f);
        return symbolTimeMs * TTH_SCALE_FACTOR;
    }

    // --- Base-91 Math & RXT Conversion Helpers ---

    int clamp(int val, int minVal, int maxVal) {
        if (val < minVal) return minVal;
        if (val > maxVal) return maxVal;
        return val;
    }

    char encodeRSSI(int rssi_dBm) {
        int v_rssi = clamp((int)round((rssi_dBm - RSSI_MIN) / RSSI_RES), 0, RXT_MAX_ALPHABET);
        return (char)(v_rssi + ASCII_OFFSET);
    }

    // Callsign this station writes into the path when it digipeats.
    String pathIdentity() {
        return Config.tacticalCallsign == "" ? Config.callsign : Config.tacticalCallsign;
    }

    String buildRxtTuple(int rssi_val, float snr_val, int fo_val, unsigned long tth_val) {
        float tthScale = currentTthScale();

        String tuple = "";
        tuple += RXT_Protocol::fingerprint(pathIdentity().c_str());
        tuple += encodeRSSI(rssi_val);
        tuple += encodeSNR(snr_val);
        tuple += encodeFO(fo_val);
        tuple += encodeTTH(tth_val, tthScale);
        return tuple;
    }

    String attachRxtTrailer(const String& packet, const String& newTuple) {
        return String(RXT_Protocol::attachTrailer(packet.c_str(), newTuple.c_str(),
                                                  Config.digi.regionalAliases.c_str()).c_str());
    }        

    String stripRxtTrailer(const String& packet, String* outTuple) {
        if (lastNativeRxt.native && NATIVE_APRS::samePacketContent(lastNativeRxt.packet, packet.c_str())) {
            if (outTuple != nullptr) *outTuple = lastRxtField;
            return packet;
        }
        std::string tuples;
        std::string clean = RXT_Protocol::stripTrailer(packet.c_str(), outTuple == nullptr ? nullptr : &tuples,
                                                       Config.digi.regionalAliases.c_str());
        if (outTuple != nullptr) *outTuple = tuples.c_str();
        return String(clean.c_str());
    }

    String getLastRxtField() {
        return lastRxtField;
    }

    std::vector<RxtHopMetric> getDecodedRxtMetrics(const String& packet) {
        std::vector<RxtHopMetric> realHops; // hops with actual RXT-measured data

        String sourceCall = "UNKNOWN";
        int gtIdx = packet.indexOf('>');
        if (gtIdx != -1) {
            sourceCall = packet.substring(0, gtIdx);
        }

        // Build the full path node list through the last
        // starred element -- anything beyond it (e.g. a trailing WIDE2-1)
        // hasn't transmitted this packet yet and must not be treated as a hop.
        // This runs regardless of whether a trailer is present: the physical
        // chain of hops is a fact about the path, not about which of those
        // hops happened to be RXT-instrumented.
        std::vector<String> usedPathNodes;
        for (const std::string& node : RXT_Protocol::usedPathNodes(
                 packet.c_str(), Config.digi.regionalAliases.c_str())) {
            usedPathNodes.push_back(node.c_str());
        }

        if (usedPathNodes.empty()) {
            // Zero hops have actually occurred yet -- nothing to report,
            // real or NA.
            return realHops; // empty
        }

        // Decode any real tuples present. If there's no valid trailer yet
        // (no RXT-capable digi has touched this packet), realHops simply
        // stays empty and every hop below will show as NA -- the full
        // chain is still reported either way, for visual consistency.
        const size_t tupleBytes = RXT_Protocol::TUPLE_BYTES;
        if (lastRxtField.length() >= tupleBytes && lastRxtField.length() % tupleBytes == 0) {
            // Decoding node's own live modem config -- valid for this network
            // since all infrastructure nodes run a fixed SF/BW/CR; gear-shifting
            // is out-of-band for these statistics.
            float tthScale = currentTthScale();

            // Attribute each tuple to the used path node whose fingerprint
            // matches its ID, in path order. A tuple matching nothing stays
            // visible as an unidentified relay rather than being guessed, and
            // a tuple that several relays of the path can have produced is
            // reported under all their names ("A|B").
            std::vector<std::string> nodes;
            for (const String& node : usedPathNodes) nodes.push_back(node.c_str());
            std::vector<std::vector<int>> owners;
            if (lastNativeRxt.native && packet == lastNativeRxt.packet.c_str()) {
                for (int owner : NATIVE_APRS::tupleOwners(lastNativeRxt.packet,
                         lastNativeRxt.tuples, Config.digi.regionalAliases.c_str())) {
                    owners.push_back(owner < 0 ? std::vector<int>{} : std::vector<int>{owner});
                }
            } else {
                owners = RXT_Protocol::tupleCandidates(lastRxtField.c_str(), nodes);
            }
            int numHops = lastRxtField.length() / tupleBytes;
            for (int i = 0; i < numHops; i++) {
                String hopTuple = lastRxtField.substring(i * tupleBytes, (i + 1) * tupleBytes);

                RxtHopMetric hop;
                hop.hasData = true;
                hop.rssi = decodeRSSI(hopTuple.charAt(1));
                hop.snr  = decodeSNR(hopTuple.charAt(2));
                hop.fo   = decodeFO(hopTuple.charAt(3));
                hop.tth  = decodeTTH(hopTuple.charAt(4), tthScale);
                for (size_t tupleByte = 0; tupleByte < tupleBytes; tupleByte++) {
                    hop.rawTuple[tupleByte] = hopTuple.charAt(tupleByte);
                }
                hop.rawTuple[tupleBytes] = '\0';

                const std::vector<int>& candidates = owners[i];
                if (candidates.size() == 1) {
                    const int match = candidates[0];
                    hop.toNode   = usedPathNodes[match];
                    hop.fromNode = (match == 0) ? sourceCall : usedPathNodes[match - 1];
                } else if (candidates.empty()) {
                    hop.toNode   = "RXT_NODE_" + String(i + 1);
                    hop.fromNode = "UNKNOWN";
                } else {
                    hop.toNode = "";
                    for (int candidate : candidates) {
                        if (hop.toNode.length() > 0) hop.toNode += "|";
                        hop.toNode += usedPathNodes[candidate];
                    }
                    hop.fromNode = "UNKNOWN";
                }

                realHops.push_back(hop);
            }
        }

        // Build the full physical chain -- source through the final digi --
        // as the returned result: real data where an RXT-enabled digi
        // measured a hop, hasData=false ("NA") where the hop exists in the
        // path but nothing instrumented it (including the case where no
        // trailer exists at all yet). Ordered most-recent-hop-first,
        // matching the order the packet was actually relayed toward this
        // receiver.
        std::vector<RxtHopMetric> fullChainMetrics;
        std::vector<bool> realHopEmitted(realHops.size(), false);
        std::vector<String> fullChain;
        fullChain.push_back(sourceCall);
        for (size_t i = 0; i < usedPathNodes.size(); i++) fullChain.push_back(usedPathNodes[i]);

        for (int i = (int)fullChain.size() - 1; i >= 1; i--) {
            String from = fullChain[i - 1];
            String to   = fullChain[i];

            bool found = false;
            for (size_t j = 0; j < realHops.size(); j++) {
                if (realHops[j].fromNode == from && realHops[j].toNode == to) {
                    fullChainMetrics.push_back(realHops[j]);
                    realHopEmitted[j] = true;
                    found = true;
                    break;
                }
            }
            if (!found) {
                RxtHopMetric naHop;
                naHop.hasData  = false;
                naHop.fromNode = from;
                naHop.toNode   = to;
                naHop.rssi = 0;
                naHop.snr  = 0.0f;
                naHop.fo   = 0;
                naHop.tth  = 0;
                fullChainMetrics.push_back(naHop);
            }
        }

        // A tuple whose ID matches no used path node must not disappear
        // from TNC2 output. Keep unresolved tuples visible with
        // their placeholder identity, newest tuple first like the hop chain.
        for (int i = (int)realHops.size() - 1; i >= 0; i--) {
            if (!realHopEmitted[i]) fullChainMetrics.push_back(realHops[i]);
        }

        return fullChainMetrics;
    }

    void setup() {
        if (!LACF::start()) Utils::println("[LACF] Codec not started, LACF frames will be refused");
        #if defined (LIGHTGATEWAY_1_0) || defined(LIGHTGATEWAY_PLUS_1_0)
            pinMode(RADIO_VCC_PIN,OUTPUT);
            digitalWrite(RADIO_VCC_PIN,HIGH);
            loraSPI.begin(RADIO_SCLK_PIN, RADIO_MISO_PIN, RADIO_MOSI_PIN, RADIO_CS_PIN);
        #else
            #ifdef TTGO_T_BEAM_1W
                pinMode(SPI_SHARED_CS_PIN, OUTPUT);
                digitalWrite(SPI_SHARED_CS_PIN, HIGH);
                pinMode(RADIO_VCC_PIN, OUTPUT);
                digitalWrite(RADIO_VCC_PIN, HIGH);
                delay(10);
            #endif
            SPI.begin(RADIO_SCLK_PIN, RADIO_MISO_PIN, RADIO_MOSI_PIN);
        #endif
        #ifdef RADIO_ANT_SW_PIN     // RAK3312 antenna switch needs power
            pinMode(RADIO_ANT_SW_PIN, OUTPUT);
            digitalWrite(RADIO_ANT_SW_PIN, RADIO_ANT_SW_ON_STATE);
        #endif
        float freq = (float)Config.loramodule.rxFreq / 1000000;
        #if defined(RADIO_HAS_XTAL)
            radio.XTAL = true;
        #endif
        #if (defined(RADIO_RXEN) && defined(RADIO_TXEN))    // before begin() so RF switch is driven from start (Ebyte E22/E32 1W, QRP Labs LightGateway)
            radio.setRfSwitchPins(RADIO_RXEN, RADIO_TXEN);
        #elif defined(RADIO_RXEN) && defined(RADIO_DIO2_RF_SWITCH)
            radio.setRfSwitchPins(RADIO_RXEN, RADIOLIB_NC);
        #endif
        int state = radio.begin(freq);
        if (state != RADIOLIB_ERR_NONE) {
            Utils::println("Starting LoRa failed! State: " + String(state));
            REMOTE_CONFIG::restorePrevious();   // after an unconfirmed remote change: restarts on the previous link
            while (true) { delay(60000); REMOTE_CONFIG::restorePrevious(); }
        }
        #if defined(HAS_SX1262) || defined(HAS_SX1268) || defined(HAS_LLCC68)
            radio.setDio1Action(setFlag);
        #endif
        #if defined(HAS_SX1278) || defined(HAS_SX1276)
            radio.setDio0Action(setFlag, RISING);
        #endif

        radio.setSpreadingFactor(Config.loramodule.rxSpreadingFactor);
        radio.setCodingRate(Config.loramodule.rxCodingRate4);
        float signalBandwidth = Config.loramodule.rxSignalBandwidth / 1000;
        radio.setBandwidth(signalBandwidth);
        radio.setCRC(true);

        /*#ifdef SX126X_DIO2_AS_RF_SWITCH
        radio.setRfSwitchPins(RADIO_RXEN, RADIOLIB_NC);
        radio.setDio2AsRfSwitch(true);
        #endif*/

        int power = validPower(Config.loramodule.power);
        if (power != Config.loramodule.power) {
            Utils::println("LoRa power adjusted: " + String(Config.loramodule.power) + " -> " + String(power));
        }
        #ifdef HAS_1W_LORA  // Ebyte E22 400M30S (SX1268) / 900M30S (SX1262) / Ebyte E220 400M30S (LLCC68)
            state = radio.setOutputPower(power); // max value 20dB for 1W modules as they have Low Noise Amp
            radio.setCurrentLimit(140); // to be validated (100 , 120, 140)?
        #endif
        #if defined(HAS_SX1278) || defined(HAS_SX1276)
            state = radio.setOutputPower(power);
            radio.setCurrentLimit(100);
        #endif
        #if (defined(HAS_SX1268) || defined(HAS_SX1262)) && !defined(HAS_1W_LORA)
            state = radio.setOutputPower(power + 2);
            radio.setCurrentLimit(140);
        #endif

        #if defined(HAS_SX1262) || defined(HAS_SX1268) || defined(HAS_LLCC68)
            radio.setRxBoostedGainMode(true);
        #endif

        #if (defined(HAS_TCXO) && !defined(HAS_1W_LORA)) || defined(RADIO_DIO2_RF_SWITCH)
            radio.setDio2AsRfSwitch();
        #endif
        #ifdef HAS_TCXO
            radio.setTCXO(1.8);
        #endif

        if (state == RADIOLIB_ERR_NONE) {
            Utils::println("init : LoRa Module    ...    done!");
        } else {
            Utils::println("Starting LoRa failed! State: " + String(state));
            REMOTE_CONFIG::restorePrevious();
            while (true) { delay(60000); REMOTE_CONFIG::restorePrevious(); }
        }
    }

    void changeFreqTx() {
        float freq = (float)Config.loramodule.txFreq / 1000000;
        radio.setFrequency(freq);
        radio.setSpreadingFactor(Config.loramodule.txSpreadingFactor);
        radio.setCodingRate(Config.loramodule.txCodingRate4);
        float signalBandwidth = Config.loramodule.txSignalBandwidth / 1000;
        radio.setBandwidth(signalBandwidth);
    }

    void changeFreqRx() {
        float freq = (float)Config.loramodule.rxFreq / 1000000;
        radio.setFrequency(freq);
        radio.setSpreadingFactor(Config.loramodule.rxSpreadingFactor);
        radio.setCodingRate(Config.loramodule.rxCodingRate4);
        float signalBandwidth = Config.loramodule.rxSignalBandwidth / 1000;
        radio.setBandwidth(signalBandwidth);
    }

    // A CAD scan takes the radio out of receive mode and drops a frame
    // being received. Report a frame whose header is decoded but not its
    // end, or one received but not read yet, so the caller can delay its
    // transmission. The guard covers the longest SF12 frame.
    bool isReceiving() {
        static unsigned long busySince = 0;
        bool busy = !transmitFlag &&
            (operationDone || radio.checkIrq(RADIOLIB_IRQ_HEADER_VALID) == 1);
        if (!busy) {
            busySince = 0;
            return false;
        }
        if (busySince == 0) busySince = millis();
        return millis() - busySince < 10000;
    }

    bool doCAD() {
        return radio.scanChannel() != RADIOLIB_CHANNEL_FREE;    
    }

    bool doDIFS() {
        for (uint8_t i = DIFS_SLOTS; i > 0; i--) {
            if (doCAD()) return false;
        }
        return true;
    }

    void waitForDIFS() {
        while (!doDIFS()) {
            Serial.println("CAD/DIFS failed, retry...");
        }
    }

    void doBEB() {
        int backoffCounter = random(1, backoffMax + 1);
        while (backoffCounter > 0) {
            if (doCAD()) {
                waitForDIFS();  
            } else {
                backoffCounter--;
            }
        }
    }

    // One DIFS and backoff attempt that gives up at the first busy slot,
    // so the radio can go back to receiving the frame on the channel
    // instead of scanning until it is free.
    bool tryChannelAccess() {
        if (!doDIFS()) return false;
        for (int slots = random(1, backoffMax + 1); slots > 0; slots--) {
            if (doCAD()) return false;
        }
        return true;
    }

    RxtRxContext captureRxtRxContext() {
        return {rxCompletedMillis > 0, rssi, snr, freqOffset, rxCompletedMillis, lastNativeRxt};
    }

    bool takeCrcError(RxtRxContext& context) {
        if (!crcErrorPending) return false;
        context = lastCrcError;
        crcErrorPending = false;
        return true;
    }

    String formatCrcError(const RxtRxContext& context) {
        return "CRC ERROR RSSI:" + String(context.rssi) +
               " SNR:" + (context.snr >= 0 ? "+" : "") + String(context.snr, 2) +
               " FO:" + (context.fo >= 0 ? "+" : "") + String(context.fo);
    }

    // Native form of a text packet, or empty when it has to go as text.
    std::vector<uint8_t> nativeFrame(const std::string& text,
                                    const RxtRxContext* context = nullptr,
                                    const std::string& relayPacket = "",
                                    const String& localTuple = "") {
        std::string tnc2;
        std::vector<NATIVE_APRS::RxtTuple> rxt;
        std::vector<uint8_t> frame;
        if (context != nullptr && context->nativeRxt.native) {
            tnc2 = relayPacket;
            if (!NATIVE_APRS::remapRxt(context->nativeRxt, tnc2,
                                     Config.digi.regionalAliases.c_str(), rxt)) return {};
            if (localTuple.length() && !NATIVE_APRS::appendRelayTuple(tnc2, pathIdentity().c_str(),
                    localTuple.substring(1).c_str(), Config.digi.regionalAliases.c_str(), rxt)) return {};
        } else if (!NATIVE_APRS::fromText(text, Config.digi.regionalAliases.c_str(), tnc2, rxt)) {
            return {};
        }
        if (!NATIVE_APRS::encode(tnc2, rxt, frame) || frame.size() > RXT_Protocol::LORA_MAX_PAYLOAD_BYTES) {
            return {};
        }
        return frame;
    }

    // Every blocking transmission goes through here, firmware updates included.
    int transmitFrame(const uint8_t* data, size_t size) {
        THERMAL_Utils::transmissionStarts();
        const uint32_t start = millis();
        const int state = radio.transmit(const_cast<uint8_t*>(data), size);
        THERMAL_Utils::transmissionEnds(millis() - start);
        return state;
    }

    // Returns false only when deferIfBusy is set and the channel was busy:
    // the packet was not sent and stays with the caller.
    bool sendNewPacket(const String& rawPacket, const RxtRxContext* rxtContext, bool deferIfBusy) {
        if (!Config.loramodule.txActive) return true;
        if (THERMAL_Utils::transmissionBlocked()) {
            Utils::println("[TX] Packet dropped: power amplifier too hot");
            return true;
        }
        const int format = LACF::transmitFormat(Config.loramodule.txFormat,
                                                rxtContext ? &rxtContext->nativeRxt : nullptr);
        if (format == 3 && !LACF::start()) Utils::println("[LACF] Codec not started");
        const bool lacfRelay = format == 3 && rxtContext;
        const bool relayOnly = rxtContext && rxtContext->nativeRxt.relayOnly;
        if (rxtContext && !rxtContext->nativeRxt.lacfFrame.empty() && !lacfRelay) return true;
        const bool ownBeacon = format == 3 && !rxtContext && packetIsBeacon;
        static uint32_t lastAnnouncement = 0;
        static bool announced = false;
        bool sendingCapability = false;
        bool binaryTuple = false;
        std::vector<uint8_t> native;
        if (lacfRelay) {
            // Reserve the tuple before CAD. Its four values can be filled just before TX.
            const bool measure = Config.rxtEnabled && rxtContext->valid &&
                                 !RXT_Protocol::isAprsMessage(rawPacket.c_str());
            if (!LACF::rewrite(rxtContext->nativeRxt.lacfFrame, rawPacket.c_str(), pathIdentity().c_str(),
                               measure ? "!!!!" : "", native, &binaryTuple, relayOnly)) {
                LACF_Test::trace("[LACF-DROP] relay refused");
                return true; // A rejected relay must never be regenerated as text.
            }
        } else if (format == 3) {
            std::string packet;
            std::vector<NATIVE_APRS::RxtTuple> tuples;
            if (!LACF::pathAllowed(rawPacket.c_str())) return true;
            if (NATIVE_APRS::fromText(rawPacket.c_str(), Config.digi.regionalAliases.c_str(), packet, tuples)) {
                if (ownBeacon && (!announced || millis() - lastAnnouncement >= 3600000UL)) {
                    const auto& lora = Config.loramodule;
                    const int role = !lora.rxActive ? 0 : !Config.digi.mode ? 1 : Config.aprs_is.active ? 5 : 2;
                    uint8_t cap[4];
                    if (LACF::capability(role, lora.rxSpreadingFactor, lora.rxSignalBandwidth,
                                        lora.rxCodingRate4, lora.power, lora.rxFreq, cap))
                        sendingCapability = LACF::encode(packet, tuples, native, nullptr, cap);
                }
                if (!sendingCapability) LACF::encode(packet, tuples, native);
            }
        }
        // Text is an export for legacy peers. Native transmission below uses
        // the queued snapshot directly, including colliding fingerprints.
        String relayPacket = rawPacket;
        size_t nativeTupleCount = 0;
        if (!relayOnly && rxtContext != nullptr && rxtContext->nativeRxt.native) {
            std::vector<NATIVE_APRS::RxtTuple> tuples;
            if (NATIVE_APRS::remapRxt(rxtContext->nativeRxt, rawPacket.c_str(),
                                     Config.digi.regionalAliases.c_str(), tuples)) {
                nativeTupleCount = tuples.size();
                relayPacket = NATIVE_APRS::toText(rawPacket.c_str(), tuples,
                                                Config.digi.regionalAliases.c_str()).c_str();
            }
        }
        // Check before changing frequency, LED state or waiting for the
        // channel. Never truncate APRS data to fit the radio's payload.
        if (native.empty() && !RXT_Protocol::fitsLoRaPayload(relayPacket.length())) {
            Utils::println("[TX] Packet rejected: " + String(relayPacket.length()) +
                           " APRS bytes exceed 252 (255 including LoRa prefix)");
            return true;
        }

        unsigned long dwellTimeMs = 0;
        if (rxtContext != nullptr && rxtContext->valid) {
            dwellTimeMs = millis() - rxtContext->completedAt;
        }

        const bool txProfileDiffers = Config.loramodule.txFreq != Config.loramodule.rxFreq ||
            Config.loramodule.txSpreadingFactor != Config.loramodule.rxSpreadingFactor ||
            Config.loramodule.txCodingRate4 != Config.loramodule.rxCodingRate4 ||
            Config.loramodule.txSignalBandwidth != Config.loramodule.rxSignalBandwidth;
        const bool useTxProfile = txProfileDiffers && (!packetIsBeacon || Config.beacon.beaconFreq == 1);
        if (useTxProfile) changeFreqTx();

        #ifdef INTERNAL_LED_PIN
            if (Config.digi.ecoMode != 1) digitalWrite(INTERNAL_LED_PIN, HIGH);    
        #endif

        unsigned long cadStart = millis();
        if (Config.loramodule.cadActive) {
            if (!deferIfBusy) {
                waitForDIFS();
                doBEB();
            } else if (!tryChannelAccess()) {
                // Listen to the frame occupying the channel; the caller
                // keeps this packet for a later attempt.
                Utils::println("[TX] Channel busy, transmission deferred");
                #ifdef INTERNAL_LED_PIN
                    if (Config.digi.ecoMode != 1) digitalWrite(INTERNAL_LED_PIN, LOW);
                #endif
                if (useTxProfile) changeFreqRx();
                operationDone = false;
                transmitFlag = false;
                radio.startReceive();
                return false;
            }
        }
        unsigned long channelWaitMs = millis() - cadStart;
        unsigned long totalDwellAndChannelMs = dwellTimeMs + channelWaitMs;

        // A context exists only for a genuine relay of a frame this station's
        // LoRa receiver just heard. Self-originated content --
        // beacons, telemetry, APRS-IS-to-RF conversions, local TNC client
        // traffic, query/command responses -- has no real RF reception
        // behind it and must never carry RXT data, regardless of this
        // packet's payload shape.
        bool allowRxt = Config.rxtEnabled && rxtContext != nullptr && rxtContext->valid;
        if (!lacfRelay && nativeTupleCount >= RXT_Protocol::MAX_TUPLES) allowRxt = false;
        // Appending data to an APRS message can corrupt its message number,
        // ACK or REJ. Check the effective data type after unwrapping any
        // third-party frame(s), not only the outer payload.
        if (RXT_Protocol::isAprsMessage(rawPacket.c_str())) allowRxt = false;

        String finalPacket = relayPacket;
        String finalTuple = "";
        unsigned long finalTTH = 0;
        if (lacfRelay) {
            allowRxt = binaryTuple;
            if (binaryTuple) {
                // The relay tuple is last, immediately before the mask. Only
                // path and RXT are mutable, so the end-to-end CRC stays intact.
                finalTTH = totalDwellAndChannelMs + radio.getTimeOnAir(native.size()) / 1000;
                finalTuple = buildRxtTuple(rxtContext->rssi, rxtContext->snr, rxtContext->fo, finalTTH);
                for (unsigned i = 0; i < 4; ++i) native[native.size() - 5 + i] = finalTuple[i + 1] - 33;
            }
        } else if (allowRxt) {
            String localTuple = buildRxtTuple(rxtContext->rssi, rxtContext->snr, rxtContext->fo, totalDwellAndChannelMs);
            const std::string original(relayPacket.c_str(), relayPacket.length());
            const std::string pendingPacket = RXT_Protocol::attachTrailerWithinLimit(
                original, localTuple.c_str(), Config.digi.regionalAliases.c_str());
            if (pendingPacket == original) {
                // No room, or three tuples already present: relay unchanged
                // and do not log a local RXT tuple that was never transmitted.
                allowRxt = false;
                Utils::println("[RXT] Relaying without new tuple: trailer or payload limit");
            } else {
                // TTH covers the frame actually sent: its size does not
                // depend on the tuple values, only on their number.
                size_t totalBytes = pendingPacket.size() + RXT_Protocol::LORA_APRS_PREFIX_BYTES;
                unsigned long buildMs = 0;
                if (format == 1) {
                    const unsigned long buildStart = millis();
                    const std::vector<uint8_t> native = nativeFrame(pendingPacket, rxtContext,
                                                                   rawPacket.c_str(), localTuple);
                    buildMs = millis() - buildStart;
                    if (!native.empty()) totalBytes = native.size();
                }
                unsigned long timeOnAirMs = radio.getTimeOnAir(totalBytes) / 1000;
                // This build and the final one below both happen before the
                // transmission and take about the same time.
                finalTTH = totalDwellAndChannelMs + 2 * buildMs + timeOnAirMs;
                finalTuple = buildRxtTuple(rxtContext->rssi, rxtContext->snr, rxtContext->fo, finalTTH);
                // Both tuple encodings have the same four-byte length.
                finalPacket = attachRxtTrailer(relayPacket, finalTuple);
            }
        }

        if (format == 1 || format == 2) {
            native = nativeFrame(std::string(finalPacket.c_str(), finalPacket.length()),
                                 rxtContext, rawPacket.c_str(), allowRxt ? finalTuple : String(""));
            if (native.empty() && format == 1 && Config.loramodule.txFormat == 3) {
                // A failed draft-0 relay has no TX completion to restart reception.
                Utils::println("[NATIVE] Relay refused");
                #ifdef INTERNAL_LED_PIN
                    if (Config.digi.ecoMode != 1) digitalWrite(INTERNAL_LED_PIN, LOW);
                #endif
                if (useTxProfile) changeFreqRx();
                operationDone = false;
                transmitFlag = false;
                radio.startReceive();
                return true;
            }
            if (native.empty()) Utils::println("[NATIVE] Sent as text: packet cannot be encoded");
        }
        int state;
        const unsigned long txStartMs = millis();
        if ((format == 1 || format == 3) && !native.empty()) {
            state = transmitFrame(native.data(), native.size());
            if (format == 3) {
                const unsigned long txEndMs = millis();
                if (sendingCapability && state == RADIOLIB_ERR_NONE) {
                    announced = true;
                    lastAnnouncement = txEndMs;
                }
                const bool copied = rxtContext != nullptr && !rxtContext->nativeRxt.lacfFrame.empty();
                LACF_Test::trace("[LACF-TX] state=" + String(state) +
                                 " mode=" + (copied ? "copy" : "encode") +
                                 " len=" + String(native.size()) +
                                 " hex=" + LACF::hex(native.data(), native.size()).c_str() +
                                 " tnc2=" + rawPacket +
                                 " tuple=" + finalTuple +
                                 " tth_sent_ms=" + String(finalTTH) +
                                 " toa_calc_ms=" + String(radio.getTimeOnAir(native.size()) / 1000) +
                                 " tx_ms=" + String(txEndMs - txStartMs) +
                                 " channel_wait_ms=" + String(channelWaitMs) +
                                 " rx_end_to_tx_end_ms=" + String(rxtContext != nullptr && rxtContext->valid
                                     ? txEndMs - rxtContext->completedAt : 0) +
                                 " stack_unused=" + String(LACF::stackUnusedBytes()));
            }
        } else {
            // RXT content travels after a zero byte, out of sight of firmware
            // that reads the payload as a C string, so every other station
            // sees and uploads the untouched text packet.
            const std::string frame = std::string("\x3c\xff\x01") + RXT_Protocol::toExtensionPayload(
                std::string(finalPacket.c_str(), finalPacket.length()), Config.digi.regionalAliases.c_str());
            state = transmitFrame(reinterpret_cast<const uint8_t*>(frame.data()), frame.size());
            if (state == RADIOLIB_ERR_NONE && format == 2 && !native.empty()) {
                state = transmitFrame(native.data(), native.size());
            }
        }
        transmitFlag = true;
        if (!native.empty() && !relayOnly) {
            Utils::println("[NATIVE] Tx " + String(native.size()) + " bytes (text frame " +
                           String(finalPacket.length() + RXT_Protocol::LORA_APRS_PREFIX_BYTES) + " bytes)");
        }

        if (state == RADIOLIB_ERR_NONE && relayOnly) {
            LACF_Test::trace("[LACF-TX] relay only");
        } else if (state == RADIOLIB_ERR_NONE) {
            if (Config.syslog.active && networkManager->isConnected()) {
                SYSLOG_Utils::logLoRaTx(finalPacket);
            }
            Utils::print("---> LoRa Packet Tx : ");
            Utils::println(finalPacket);
            if (allowRxt) {
                SD_Utils::logRxtTx(finalPacket, rxtContext->rssi, rxtContext->snr,
                                   rxtContext->fo, finalTTH, finalTuple);
            }
        } else {
            Utils::print(F("failed, code "));
            Utils::println(String(state));
        }

        #ifdef INTERNAL_LED_PIN
            if (Config.digi.ecoMode != 1) digitalWrite(INTERNAL_LED_PIN, LOW);      
        #endif

        if (useTxProfile) changeFreqRx();
        return true;
    }

    // A verified, undecodable frame stays strictly within the radio queue.
    static bool queueRelayOnly(const uint8_t* data, size_t length) {
        const bool digiEnabled = (Config.digi.mode >= 1 && Config.digi.mode <= 3) || backupDigiMode;
        if (!Config.loramodule.txActive || !digiEnabled) return false;
        std::string header, identity;
        if (!LACF::relayHeader(data, length, header, identity)) return false;
        const String front(header.c_str());
        const String sender = front.substring(0, front.indexOf('>'));
        if (sender == pathIdentity() || sender == Config.callsign || STATION_Utils::isBlacklisted(sender) ||
            (Config.tacticalCallsign == "" && !Utils::callsignIsValid(sender)) ||
            front.indexOf("NOGATE") >= 0 || front.indexOf("TCPIP") >= 0) return false;
        const String path = DIGI_Utils::generateDigipeatedPacket(front, false, true);
        if (!path.length()) return false;
        static PACKET_DEDUP::Cache copies;
        if (!copies.claim(identity, "", PACKET_DEDUP::DIGI, millis())) return false;
        rssi = radio.getRSSI();
        snr = radio.getSNR();
        freqOffset = radio.getFrequencyError();
        rxCompletedMillis = millis();
        if (!rxCompletedMillis) return false;
        lastNativeRxt.native = true;
        lastNativeRxt.relayOnly = true;
        lastNativeRxt.lacfFrame.assign(data, data + length);
        STATION_Utils::addToOutputPacketBuffer(path, false, true);
        return true;
    }

    // Native RXT stays in a separate, indexed snapshot; only APRS text is
    // returned to the application. A text frame keeps the
    // behaviour of readData(String&), which stops at the first zero byte.
    static bool otaFastProfile=false;
    static labota::RadioProfile otaSelectedProfile;
    static bool otaCustomProfile=false;
    static bool otaRendezvous=false,otaInnerFast=false,otaProfileKnown=true;
    static labota::RadioProfile otaRendezvousProfile,otaAppliedProfile;
    bool otaProfileSupported(const labota::RadioProfile& p) {
#if defined(HAS_SX1278)
        return p.valid(labota::RadioChip::SX1278);
#elif defined(HAS_SX1276)
        return p.valid(labota::RadioChip::SX1276);
#elif defined(HAS_SX1262)
        return p.valid(labota::RadioChip::SX1262);
#elif defined(HAS_SX1268)
        return p.valid(labota::RadioChip::SX1268);
#elif defined(HAS_LLCC68)
        return p.valid(labota::RadioChip::LLCC68);
#else
        return false;
#endif
    }
    bool configureOtaFastProfile(const labota::RadioProfile& p,bool custom) {
        if(otaInnerFast || (otaFastProfile && !otaRendezvous) || (custom && !otaProfileSupported(p)))return false;
        otaSelectedProfile=custom?p:labota::RadioProfile();otaCustomProfile=custom;return true;
    }
    static labota::RadioProfile otaNormalProfile() {
        int power=validPower(Config.loramodule.power);
#if (defined(HAS_SX1268) || defined(HAS_SX1262)) && !defined(HAS_1W_LORA)
        power+=2; // same board adjustment as setup()
#endif
        return {uint32_t(Config.loramodule.rxFreq),uint32_t(Config.loramodule.rxSignalBandwidth),
                uint8_t(Config.loramodule.rxSpreadingFactor),uint8_t(Config.loramodule.rxCodingRate4),int8_t(power)};
    }
    labota::RadioProfile otaServiceProfile() {return otaNormalProfile();}
    bool readOtaProfile(labota::RadioProfile& p) {
        if(!otaProfileKnown)return false;
        p=otaFastProfile?otaAppliedProfile:otaNormalProfile();return true;
    }
    static bool applyOtaProfile(const labota::RadioProfile& p,bool power) {
        bool ok=radio.standby()==RADIOLIB_ERR_NONE;
        ok=(radio.setFrequency(float(p.frequencyHz)/1000000.0f)==RADIOLIB_ERR_NONE) && ok;
        ok=(radio.setSpreadingFactor(p.sf)==RADIOLIB_ERR_NONE) && ok;
        // SX1278 RadioLib 7.6 refreshes its LDRO cache in setBandwidth,
        // but not in setSpreadingFactor. Apply BW last for accurate airtime.
        ok=(radio.setBandwidth(float(p.bandwidthHz)/1000.0f)==RADIOLIB_ERR_NONE) && ok;
        ok=(radio.setCodingRate(p.cr)==RADIOLIB_ERR_NONE) && ok;
        if(power)ok=(radio.setOutputPower(p.power)==RADIOLIB_ERR_NONE) && ok;
        return ok;
    }
    bool setOtaFastProfile(bool fast) {
        auto next=fast?otaSelectedProfile:otaRendezvous?otaRendezvousProfile:otaNormalProfile();
        if(fast && !otaCustomProfile) {
            labota::RadioProfile current;
            if(!readOtaProfile(current))return false;
            next.power=current.power; // legacy fast requests did not change TX power
        }
#ifdef HAS_1W_LORA
        next.power=OTA_POWER::applied(next.power,otaNormalProfile().power,true);
#endif
        bool ok=applyOtaProfile(next,true);
        operationDone=false;transmitFlag=false;
        ok=(radio.startReceive()==RADIOLIB_ERR_NONE) && ok;
        if(!ok && fast) {
            otaProfileKnown=applyOtaProfile(otaNormalProfile(),true);
            otaProfileKnown=(radio.startReceive()==RADIOLIB_ERR_NONE) && otaProfileKnown;
            otaFastProfile=false;otaInnerFast=false;return false;
        }
        otaProfileKnown=ok;otaAppliedProfile=next;
        otaInnerFast=fast;otaFastProfile=fast || otaRendezvous;
        return ok;
    }
    bool setRendezvousProfile(const labota::RadioProfile& p,bool enabled) {
        if(enabled && (otaFastProfile || !otaProfileSupported(p)))return false;
        otaRendezvous=enabled;otaRendezvousProfile=p;
        return setOtaFastProfile(false);
    }
    // Bench bridge profile, held until setOtaFastProfile(false).
    bool setBridgeProfile(const labota::RadioProfile& p) {
        if(!otaProfileSupported(p))return false;
        otaSelectedProfile=p;otaCustomProfile=true;return setOtaFastProfile(true);
    }
    static OtaTxStats otaTxTotals;
    static portMUX_TYPE otaStatsMux=portMUX_INITIALIZER_UNLOCKED;
    OtaTxStats otaTxStats() {
        portENTER_CRITICAL(&otaStatsMux);OtaTxStats copy=otaTxTotals;portEXIT_CRITICAL(&otaStatsMux);return copy;
    }
    static bool isOtaStatsRead(const uint8_t* frame,size_t size) {
        if(size>=80 && !memcmp(frame,"\x3c\xff\x7d\x01",4)) {frame+=13;size-=29;}
        return size>=51 && !memcmp(frame,"\x3c\xff\x7e\x02",4) &&
            (frame[4]==25 || (frame[4]==128 && size>=57 && frame[35]==25));
    }
    uint32_t otaTimeOnAirMs(size_t size) {return uint32_t(radio.getTimeOnAir(size)/1000);}
    bool sendOtaFrame(const uint8_t* frame,size_t size,bool channelAccess) {
        uint8_t routed[255];
        if(RF_ROUTE::routedReply()) {
            size_t count=RF_ROUTE::wrapReply(frame,size,routed);if(!count)return false;
            frame=routed;size=count;
        }
        if (!Config.loramodule.txActive || size>255 || THERMAL_Utils::transmissionBlocked()) return false;
        if (!otaFastProfile) changeFreqTx();
        if(channelAccess && Config.loramodule.cadActive && !tryChannelAccess()) {
            Serial.println("[LORA] OTA frame deferred: channel busy");
            if(!otaFastProfile)changeFreqRx();
            operationDone=false;transmitFlag=false;radio.startReceive();return false;
        }
        uint32_t estimatedAir=radio.getTimeOnAir(size);
        int result=transmitFrame(const_cast<uint8_t*>(frame),size);
        if(result!=RADIOLIB_ERR_NONE)Serial.printf("[LORA] OTA frame transmit error %d\n",result);
        if(!isOtaStatsRead(frame,size)) {
            portENTER_CRITICAL(&otaStatsMux);
            if(result==RADIOLIB_ERR_NONE) {++otaTxTotals.frames;otaTxTotals.bytes+=size;otaTxTotals.airtimeUs+=estimatedAir;}
            else ++otaTxTotals.errors;
            portEXIT_CRITICAL(&otaStatsMux);
        }
        if (!otaFastProfile) changeFreqRx();
        operationDone=false;
        transmitFlag=false;
        radio.startReceive();
        return result==RADIOLIB_ERR_NONE;
    }

    // Transmission test (see rf_test_engine.h): frames follow one another
    // without waiting for a free channel.
    bool beginTestBurst(uint32_t frequencyHz, uint32_t bandwidthHz, uint8_t sf, uint8_t codingRate) {
        if (frequencyHz == 0) { changeFreqTx(); return true; }
        return radio.standby() == RADIOLIB_ERR_NONE &&
               radio.setFrequency(frequencyHz / 1000000.0f) == RADIOLIB_ERR_NONE &&
               radio.setSpreadingFactor(sf) == RADIOLIB_ERR_NONE &&
               radio.setCodingRate(codingRate) == RADIOLIB_ERR_NONE &&
               radio.setBandwidth(bandwidthHz / 1000.0f) == RADIOLIB_ERR_NONE;
    }

    void endTestBurst() {
        radio.standby();
        changeFreqRx();
        operationDone = false;
        transmitFlag = false;
        radio.startReceive();
    }

    bool sendTestFrame(const uint8_t* frame, size_t size) {
        if (!Config.loramodule.txActive || otaFastProfile || THERMAL_Utils::transmissionBlocked()) return false;
        const int state = transmitFrame(const_cast<uint8_t*>(frame), size);
        if (state != RADIOLIB_ERR_NONE) Serial.printf("[LORA] Test frame transmit error %d\n", state);
        return state == RADIOLIB_ERR_NONE;
    }

#ifdef HAS_FREQ_CAL
    bool beginCalibration(uint32_t frequencyHz) {
        radio.standbyXOSC = true;       // keeps the oscillator warm between frames
        return beginTestBurst(frequencyHz, 125000, 12, 5) && radio.setOutputPower(0) == RADIOLIB_ERR_NONE;
    }

    bool sendCalibrationFrame(const uint8_t* frame, size_t size) {
        return radio.standby() == RADIOLIB_ERR_NONE && radio.startTransmit(const_cast<uint8_t*>(frame), size) == RADIOLIB_ERR_NONE;
    }

    void endCalibration() {
        radio.standbyXOSC = false;
        radio.setOutputPower(validPower(Config.loramodule.power));     // as in setup(), 1 W module
        endTestBurst();
    }
#endif

    String packetFromRadio(uint8_t* data, size_t length) {
        // No firmware transfer may start during a transmission test.
        if (RF_TEST::busy() && length >= 3 && data[0] == 0x3c && data[1] == 0xff &&
            (data[2] == 0x7d || data[2] == 0x7e)) return "";
        if (RF_OTA::bridgeActive() &&
            RF_OTA::bridgeFrame(data,length,radio.getRSSI(),radio.getSNR(),radio.getFrequencyError())) return "";
        if (RF_ROUTE::handle(data,length)) return "";
        if (RF_ROUTE::requiresRelay() && length>=3 && !memcmp(data,"\x3c\xff\x7e",3) &&
            !RF_OTA::servedFrame(data,length)) return "";
        if (RF_OTA::handle(data,length)) return "";
        // Received whatever lora.txFormat says. start() does nothing once the codec runs.
        if (LACF::isFrame(data, length) && LACF::start()) {
            std::string tnc2;
            std::vector<NATIVE_APRS::RxtTuple> rxt;
            LACF::Info info;
            const unsigned long startUs = micros();
            const int result = LACF::decode(data, length, tnc2, rxt, &info);
            const unsigned long decodeUs = micros() - startUs;
            if (result <= 0) {
                if (queueRelayOnly(data, length)) return "";
                LACF_Test::trace("[LACF-REJECT] reason=\"" + String(LACF::reason(result)) +
                                 "\" len=" + String(length) + " hex=" + LACF::hex(data, length).c_str());
                return "";
            }
            lastNativeRxt.native = true;
            lastNativeRxt.packet = tnc2;
            lastNativeRxt.tuples = rxt;
            lastNativeRxt.lacfFrame.assign(data, data + length);
            lastRxtField = NATIVE_APRS::rawTuples(tnc2, rxt).c_str();
            String tupleList;
            for (const auto& tuple : rxt) {
                tupleList += (tupleList.length() ? "," : "") + String(tuple.index) + ":" +
                             String(std::string(tuple.tuple, 4).c_str());
            }
            LACF_Test::trace("[LACF-RX] len=" + String(length) + " kind=" + String(info.kind) +
                             " cc=" + String(info.cc) + " ver=" + String(info.version) +
                             " cap=" + (info.hasCapability ? LACF::hex(info.capability, 4).c_str() : "-") +
                             " incomplete=" + String(info.incompleteTuples) +
                             " decode_us=" + String(decodeUs) + " rssi=" + String(radio.getRSSI()) +
                             " snr=" + String(radio.getSNR()) + " hex=" + LACF::hex(data, length).c_str() +
                             " tnc2=" + tnc2.c_str() + " tuples=" + tupleList +
                             " stack_unused=" + String(LACF::stackUnusedBytes()));
            return String(tnc2.c_str());
        }
        if (NATIVE_APRS::isNativeFrame(data, length)) {
            std::string tnc2;
            std::vector<NATIVE_APRS::RxtTuple> rxt;
            if (!NATIVE_APRS::decode(data, length, tnc2, rxt)) {
                Utils::println("[NATIVE] Undecodable frame (" + String(length) + " bytes)");
                return "";
            }
            lastNativeRxt.native = true;
            lastNativeRxt.packet = tnc2;
            lastNativeRxt.tuples = rxt;
            // Printable raw tuples for logs/JSON; attribution uses the indexed
            // snapshot above, never these derived fingerprints.
            lastRxtField = NATIVE_APRS::rawTuples(tnc2, rxt).c_str();
            Utils::println("[NATIVE] " + String(length) + " bytes -> " + String(tnc2.size()) + " bytes of text");
            return String(tnc2.c_str());
        }
        if (!LORA_FRAME::mayReadAsText(data, length)) {
            Utils::println("[LoRa] Unsupported or incomplete frame type ignored");
            return "";
        }
        // Text frame: read up to the first zero byte, as readData(String&)
        // did, but turn a hidden RXT extension back into a trailer.
        std::string payload(reinterpret_cast<const char*>(data), length);
        const bool prefixed = payload.compare(0, 3, "\x3c\xff\x01") == 0;
        std::string text = RXT_Protocol::fromExtensionPayload(prefixed ? payload.substr(3) : payload,
                                                              Config.digi.regionalAliases.c_str());
        return String(((prefixed ? std::string("\x3c\xff\x01") : std::string()) + text).c_str());
    }

    String receivePacket(String* jsonPacket) {
        String packet = "";
        lastRxtField = ""; // State hygiene reset at packet boundary
        lastNativeRxt = {};
        if (jsonPacket != nullptr) *jsonPacket = "";
        
        if (operationDone) {
            operationDone = false;
            if (transmitFlag) {
                radio.startReceive();
                transmitFlag = false;
            } else {
                // Read raw bytes: a native frame contains zero bytes, which
                // readData(String&) would cut at.
                uint8_t rxBuffer[RXT_Protocol::LORA_MAX_PAYLOAD_BYTES + 1];
                size_t rxLength = min(radio.getPacketLength(), (size_t)RXT_Protocol::LORA_MAX_PAYLOAD_BYTES);
                int state = radio.readData(rxBuffer, rxLength);
                if (state == RADIOLIB_ERR_NONE) {
                    packet = packetFromRadio(rxBuffer, rxLength);
                    rxCompletedMillis = millis();  
                    if (packet != "") {
                        if (packet.startsWith("\x3c\xff\x01")) {
                            packet = packet.substring(3);
                        }

                        // Preserve every non-empty CRC-valid RF payload for the JSON
                        // producer before applying the legacy TNC2 admission filter.
                        // The normal return value remains empty for malformed packets,
                        // so APRS-IS, digi, TNC and MQTT behavior is unchanged.
                        if (packet != "") {
                            rssi        = radio.getRSSI();
                            snr         = radio.getSNR();
                            freqOffset  = radio.getFrequencyError();
                            if (jsonPacket != nullptr) *jsonPacket = packet;
                        }
                        int gtIndex = packet.indexOf(">");
                        if (gtIndex != -1) {
                            String sender = packet.substring(0, gtIndex);
                            // Decode the RF trailer independently of application-level
                            // admission so the JSON producer can describe blacklisted
                            // receptions with the same clean/RF separation as any other
                            // CRC-valid packet.
                            String cleanPacket = stripRxtTrailer(packet, &lastRxtField);
                            if (!STATION_Utils::isBlacklisted(sender)) {
                                // Do NOT overwrite 'packet' with the stripped result -- it gets
                                // returned to the caller and ultimately reaches
                                // DIGI_Utils::generateDigipeatedPacket(). If a second RXT-capable
                                // digi forwards this packet further, its own attachRxtTrailer()
                                // call needs to see the EXISTING trailer intact in order to
                                // concatenate onto it (grow to multiple tuples) rather than
                                // starting fresh -- stripping here would silently replace, not
                                // extend, multi-hop RXT data. cleanPacket is used everywhere a
                                // trailer-free string is actually required.
                                #ifdef RXT_RAW_DEBUG
                                Serial.println("[RXT-STRIP] len=" + String(lastRxtField.length()) + " field=\"" + lastRxtField + "\"");
                                #endif

                                lastAprsPacket = APRSPacketLib::processReceivedPacket(cleanPacket, rssi, snr, freqOffset);
                                if (Config.digi.ecoMode == 0) {
                                    if (receivedPackets.size() >= 10) {
                                        receivedPackets.erase(receivedPackets.begin());
                                    }
                                    ReceivedPacket receivedPacket;
                                    receivedPacket.rxTime   = NTP_Utils::getFormatedTime();
                                    receivedPacket.receivedAtMillis = millis();
                                    // JSON serialization and textContent handle escaping.
                                    receivedPacket.packet   = cleanPacket;
                                    receivedPacket.RSSI     = rssi;
                                    receivedPacket.SNR      = snr;
                                    receivedPackets.push_back(receivedPacket);

                                    if (lastAprsPacket.type == 0 || lastAprsPacket.type == 4) {   // 0 = GPS, 4 = Mic-E (only ones with position)
                                        MAP_Utils::upsert(lastAprsPacket.sender, lastAprsPacket.latitude, lastAprsPacket.longitude, lastAprsPacket.path, lastAprsPacket.overlay + lastAprsPacket.symbol, lastAprsPacket.rssi, lastAprsPacket.snr);
                                    }
                                }

                                if (Config.syslog.active && networkManager->isConnected()) {
                                    SYSLOG_Utils::logLoRaRx(lastAprsPacket, cleanPacket, rssi, snr, freqOffset);
                                }

                                SD_Utils::beginEntry(cleanPacket, rssi, snr, freqOffset, lastRxtField); // decision is filled in later by the digi
                                TELEMETRY_Utils::incRx();
                                // Start one local-message handling cycle for this
                                // reception, shared by iGate and digi consumers.
                                // This also covers receptions waking eco mode.
                                APRS_IS_Utils::beginLoRaReception();
                                // Learn before local ACK/query handling, even
                                // with APRS-IS disabled or an RFONLY request.
                                STATION_Utils::observeReturnPath(packet);
                            } else {                                        // blacklisted sender
                                SD_Utils::beginEntry(packet, radio.getRSSI(), radio.getSNR(), radio.getFrequencyError());
                                SD_Utils::setDecision("BLACK");
                                SD_Utils::endEntry();
                                TELEMETRY_Utils::incDrop();
                                packet = "";
                            }
                        } else {
                            packet = "";                                    // malformed header, no '>'
                        }
                        return packet;
                    }
                } else if (state == RADIOLIB_ERR_CRC_MISMATCH) {
                    rssi        = radio.getRSSI();
                    snr         = radio.getSNR();
                    freqOffset   = radio.getFrequencyError();
                    lastCrcError = {true, rssi, snr, freqOffset, millis()};
                    crcErrorPending = true;
                    Utils::println(formatCrcError(lastCrcError));
                    if (Config.syslog.active && networkManager->isConnected()) {
                        SYSLOG_Utils::logCRCError("", rssi, snr, freqOffset);
                    }
                    SD_Utils::logCRC(rssi, snr, freqOffset);
                    packet = "";
                } else {
                    Utils::print(F("failed, code "));
                    Utils::println(String(state));
                    packet = "";
                }
            }
        }
        return packet;
    }

    String receivePacketFromSleep() {
        transmitFlag = false;
        operationDone = true;
        return receivePacket();
    }

#ifdef LACF_RF_TEST
    // Exact bytes, for the deliberately damaged frames of the trials: the radio
    // adds a valid CRC, so only the application checks can refuse them.
    void transmitRawForTest(const uint8_t* data, size_t size) {
        if (Config.loramodule.txFreq != Config.loramodule.rxFreq) changeFreqTx();
        const int state = transmitFrame(data, size);
        transmitFlag = true;
        LACF_Test::trace("[LACF-TX] state=" + String(state) + " mode=raw len=" + String(size) +
                         " hex=" + LACF::hex(data, size).c_str());
        if (Config.loramodule.txFreq != Config.loramodule.rxFreq) changeFreqRx();
    }
#endif

    void wakeRadio() {
        radio.startReceive();
    }

    void sleepRadio() {
        radio.sleep();
        #ifdef RADIO_ANT_SW_PIN
            digitalWrite(RADIO_ANT_SW_PIN, !RADIO_ANT_SW_ON_STATE);
        #endif
    }

}
