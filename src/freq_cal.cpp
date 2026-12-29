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

#include <Preferences.h>
#include <driver/mcpwm.h>
#include <time.h>
#include "configuration.h"
#include "freq_cal.h"
#include "freq_cal_math.h"
#include "gps_utils.h"
#include "lora_utils.h"
#include "rf_ota.h"
#include "rf_route.h"
#include "rf_test.h"
#include "rf_test_engine.h"

extern Configuration    Config;
extern bool             isUpdatingOTA;


namespace FREQ_CAL {

#ifdef HAS_FREQ_CAL

    enum Phase { IDLE, STARTING, BEFORE, FRAMES, AFTER };

    constexpr uint32_t      PULSES_TIMEOUT_MS   = 300000;

    static volatile Phase   phase               = IDLE;     // the WebUI task only moves IDLE to STARTING
    static uint32_t         frequency           = 0;
    static uint32_t         phaseStart          = 0;
    static double           secondBefore        = 0.0;
    static std::vector<double> longUs, shortUs;

    // The capture unit of the ESP32 dates the edges itself: an interrupt served
    // late, which is common with Wi-Fi, does not change the values.
    constexpr double        TICKS_PER_US        = 80.0;
    constexpr uint32_t      TICKS_PER_SECOND    = 80000000;
    static portMUX_TYPE     captureMux          = portMUX_INITIALIZER_UNLOCKED;
    static uint32_t         pulseTicks[PULSES];
    static uint32_t         pulseRun            = 0;        // seconds without a gap, up to the last pulse
    static uint32_t         pulseLast           = 0;
    static uint32_t         pulseLastMs         = 0;
    static uint32_t         startTicks          = 0;
    static uint32_t         endTicks            = 0;
    static volatile bool    frameEnded          = false;

    static bool IRAM_ATTR onCapture(mcpwm_unit_t, mcpwm_capture_channel_id_t channel, const cap_event_data_t* event, void*) {
        const uint32_t ticks = event->cap_value;
        portENTER_CRITICAL_ISR(&captureMux);
        if (channel == MCPWM_SELECT_CAP1) {
            startTicks = ticks;             // BUSY falls: the transmitter runs
        } else if (channel == MCPWM_SELECT_CAP2) {
            endTicks    = ticks;            // DIO1 rises: end of the frame
            frameEnded  = true;
        } else {
            // The slow end of the pulse, 100 ms later, gives many edges again.
            const uint32_t nowMs = millis(), interval = ticks - pulseLast;
            if (nowMs - pulseLastMs > 500) {
                const bool follows = nowMs - pulseLastMs < 1500 && interval > TICKS_PER_SECOND - 16000 && interval < TICKS_PER_SECOND + 16000;
                pulseRun    = follows ? pulseRun + 1 : 1;
                pulseTicks[(pulseRun - 1) % PULSES] = ticks;
                pulseLast   = ticks;
                pulseLastMs = nowMs;
            }
        }
        portEXIT_CRITICAL_ISR(&captureMux);
        return false;
    }

    static bool captureOn() {
        pulseRun = 0;
        mcpwm_capture_config_t config = {};
        config.cap_edge     = MCPWM_POS_EDGE;
        config.cap_prescale = 1;
        config.capture_cb   = onCapture;
        bool ok = mcpwm_gpio_init(MCPWM_UNIT_0, MCPWM_CAP_0, GPS_PPS_PIN) == ESP_OK &&
                  mcpwm_gpio_init(MCPWM_UNIT_0, MCPWM_CAP_1, RADIO_BUSY_PIN) == ESP_OK &&
                  mcpwm_gpio_init(MCPWM_UNIT_0, MCPWM_CAP_2, RADIO_DIO1_PIN) == ESP_OK &&
                  mcpwm_capture_enable_channel(MCPWM_UNIT_0, MCPWM_SELECT_CAP0, &config) == ESP_OK &&
                  mcpwm_capture_enable_channel(MCPWM_UNIT_0, MCPWM_SELECT_CAP2, &config) == ESP_OK;
        config.cap_edge     = MCPWM_NEG_EDGE;
        return ok && mcpwm_capture_enable_channel(MCPWM_UNIT_0, MCPWM_SELECT_CAP1, &config) == ESP_OK;
    }

    static void captureOff() {
        mcpwm_capture_disable_channel(MCPWM_UNIT_0, MCPWM_SELECT_CAP0);
        mcpwm_capture_disable_channel(MCPWM_UNIT_0, MCPWM_SELECT_CAP1);
        mcpwm_capture_disable_channel(MCPWM_UNIT_0, MCPWM_SELECT_CAP2);
    }

    // The last PULSES pulses, in microseconds from the first one; empty until there are enough.
    static std::vector<double> pulses() {
        uint32_t copy[PULSES], run, lastMs;
        portENTER_CRITICAL(&captureMux);
        run     = pulseRun;
        lastMs  = pulseLastMs;
        memcpy(copy, pulseTicks, sizeof(copy));
        portEXIT_CRITICAL(&captureMux);
        std::vector<double> times;
        if (run < PULSES || millis() - lastMs > 1500) return times;
        uint64_t total = 0;
        for (size_t i = 0; i < PULSES; i++) {
            if (i > 0) total += uint32_t(copy[(run + i) % PULSES] - copy[(run + i - 1) % PULSES]);
            times.push_back(total / TICKS_PER_US);
        }
        return times;
    }

    static portMUX_TYPE     statusMux           = portMUX_INITIALIZER_UNLOCKED;
    static Status           shared;

    static void show(bool running, const char* step) {
        portENTER_CRITICAL(&statusMux);
        shared.running  = running;
        shared.step     = step;
        portEXIT_CRITICAL(&statusMux);
        Serial.printf("[FREQCAL] %s\n", step);
    }

    static void enter(Phase next, const char* step) {
        phase       = next;
        phaseStart  = millis();
        show(next != IDLE, step);
    }

    void setup() {
        Preferences preferences;
        if (!preferences.begin("freq-cal", true)) return;
        shared.known        = preferences.isKey("ppm");
        shared.errorPpm     = preferences.getFloat("ppm", 0.0f);
        shared.measuredAt   = preferences.getUInt("time", 0);
        preferences.end();
    }

    static void save(float errorPpm) {
        const time_t now = time(nullptr);
        const uint32_t measuredAt = now > 1767225600 ? uint32_t(now) : 0;      // 2026: the clock is set
        Preferences preferences;
        if (preferences.begin("freq-cal", false)) {
            preferences.putFloat("ppm", errorPpm);
            preferences.putUInt("time", measuredAt);
            preferences.end();
        }
        portENTER_CRITICAL(&statusMux);
        shared.known        = true;
        shared.errorPpm     = errorPpm;
        shared.measuredAt   = measuredAt;
        portEXIT_CRITICAL(&statusMux);
    }

    const char* start(uint32_t frequencyHz) {
        if (phase != IDLE) return "Already running";
        if (Config.digi.ecoMode == 1) return "Not available in Eco Mode";
        if (!Config.beacon.gpsActive) return "Turn on the GPS setting in Beaconing first";
        if (!Config.loramodule.txActive) return "LoRa transmission is off";
        if (isUpdatingOTA || RF_OTA::busy() || RF_OTA::bridgeActive() || RF_ROUTE::busy()) return "Firmware update in progress";
        if (RF_TEST::busy()) return "Transmission test in progress";
        const uint32_t service = Config.loramodule.txFreq;
        const uint32_t shift = frequencyHz > service ? frequencyHz - service : service - frequencyHz;
        if (!LoRa_Utils::validFrequency(frequencyHz) || shift > RF_TEST::kMaxShiftHz) return "Frequency more than 10 MHz away from the LoRa frequency";
        frequency   = frequencyHz;
        phase       = STARTING;
        return nullptr;
    }

    void stop(const char* reason) {
        if (phase == IDLE) return;
        if (phase == FRAMES) LoRa_Utils::endCalibration();
        captureOff();
        enter(IDLE, reason);
    }

    // true once enough seconds in a row are measured, with a current position.
    static bool measureSecond(double& length) {
        const GPS_Utils::Status gnss = GPS_Utils::status();
        if (!gnss.positionKnown || gnss.positionAgeMs > 5000) return false;
        length = secondLength(pulses());
        return length > 0.0;
    }

    static void sendFrame() {
        const bool longFrame = longUs.size() == shortUs.size();
        const size_t size = longFrame ? LONG_BYTES : SHORT_BYTES;
        std::string frame = RF_TEST::frame(Config.callsign.c_str(), "", 1, size);
        frame.resize(size, 'U');
        frameEnded = false;
        if (!LoRa_Utils::sendCalibrationFrame(reinterpret_cast<const uint8_t*>(frame.data()), size)) return stop("Failed: radio error");
        delay(2);       // the start is dated
        portENTER_CRITICAL(&captureMux);
        const uint32_t started = startTicks;    // later commands move BUSY again
        portEXIT_CRITICAL(&captureMux);
        const uint32_t since = millis();
        while (!frameEnded && millis() - since < 12000) delay(1);
        if (!frameEnded) return stop("Failed: radio error");
        portENTER_CRITICAL(&captureMux);
        const uint32_t duration = endTicks - started;
        portEXIT_CRITICAL(&captureMux);
        (longFrame ? longUs : shortUs).push_back(duration / TICKS_PER_US);
        Serial.printf("[FREQCAL] %u bytes %.2f us\n", unsigned(size), duration / TICKS_PER_US);
        if (shortUs.size() < PAIRS) return;
        LoRa_Utils::endCalibration();
        enter(AFTER, "Measuring the clock after the frames");
    }

    void loop() {
        switch (phase) {
            case IDLE: return;
            case STARTING:
                longUs.clear();
                shortUs.clear();
                if (!captureOn()) return stop("Failed: no capture unit");
                enter(BEFORE, "Measuring the clock before the frames");
                return;
            case BEFORE:
                if (measureSecond(secondBefore)) {
                    if (LoRa_Utils::isReceiving()) return;
                    if (!Config.loramodule.txActive) return stop("Failed: LoRa transmission is off");
                    enter(FRAMES, "Transmitting");
                    if (!LoRa_Utils::beginCalibration(frequency)) stop("Failed: radio error");
                    return;
                }
                break;
            case FRAMES:
                return sendFrame();
            case AFTER: {
                double secondAfter = 0.0;
                if (!measureSecond(secondAfter)) break;
                double errorPpm = 0.0;
                const char* problem = compute(longUs, shortUs, secondBefore, secondAfter, errorPpm);
                Serial.printf("[FREQCAL] ESP32 clock %+.2f then %+.2f ppm, spread %.2f and %.2f us, error %+.2f ppm%s%s\n",
                              secondBefore - 1000000.0, secondAfter - 1000000.0, spread(longUs), spread(shortUs), errorPpm,
                              problem ? ", rejected: " : "", problem ? problem : "");
                if (problem) return stop("Failed: measurement not reliable, try again");
                save(errorPpm);
                return stop("Done");
            }
        }
        if (millis() - phaseStart > PULSES_TIMEOUT_MS) stop("Failed: no steady GNSS pulses for 5 minutes");
    }

    bool transmitting() { return phase == FRAMES; }

    Status status() {
        portENTER_CRITICAL(&statusMux);
        const Status copy = shared;
        portEXIT_CRITICAL(&statusMux);
        return copy;
    }

#else

    void        setup() {}
    const char* start(uint32_t) { return "Not available on this board"; }
    void        stop(const char*) {}
    void        loop() {}
    bool        transmitting() { return false; }
    Status      status() { return Status(); }

#endif

}
