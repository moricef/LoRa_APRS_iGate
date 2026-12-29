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

#ifndef FREQ_CAL_MATH_H_
#define FREQ_CAL_MATH_H_

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

// Frequency error of the radio oscillator, from the duration of its own
// transmissions. Portable logic: no radio, no Arduino (host tested).
//
// One oscillator sets both the carrier and the length of the symbols. Long and
// short frames are timed with the ESP32 clock: their difference is a known
// number of symbols, without the fixed delays. The ESP32 clock is itself
// measured against the GNSS pulse per second (PPS).
namespace FREQ_CAL {

    constexpr size_t    PULSES          = 36;       // uninterrupted seconds before and after the frames
    constexpr size_t    PAIRS           = 5;
    constexpr size_t    LONG_BYTES      = 240;      // SF12, 125 kHz, CR 4/5, explicit header, CRC
    constexpr size_t    SHORT_BYTES     = 24;
    constexpr double    DIFFERENCE_US   = 215.0 * 32768.0;  // symbols between the two lengths
    constexpr double    MAX_WANDER_US   = 2.0;      // of a pulse, from a regular second
    constexpr double    MAX_SPREAD_US   = 5.0;      // between frames of the same length
    constexpr double    MAX_DRIFT_PPM   = 0.5;      // ESP32 clock, before against after
    constexpr double    MAX_ERROR_PPM   = 30.0;

    inline double median(std::vector<double> values) {
        if (values.empty()) return 0.0;
        std::sort(values.begin(), values.end());
        const size_t half = values.size() / 2;
        return values.size() % 2 ? values[half] : (values[half - 1] + values[half]) / 2.0;
    }

    inline double spread(const std::vector<double>& values) {
        if (values.empty()) return 0.0;
        return *std::max_element(values.begin(), values.end()) - *std::min_element(values.begin(), values.end());
    }

    // ESP32 microseconds in one true second (least squares), or 0 when the pulses
    // wander: a receiver with a poor position moves them.
    inline double secondLength(const std::vector<double>& pulses) {
        const size_t count = pulses.size();
        if (count < 3) return 0.0;
        const double middle = (count - 1) / 2.0;
        double mean = 0.0, sum = 0.0, squares = 0.0;
        for (double pulse : pulses) mean += (pulse - pulses[0]) / count;
        for (size_t i = 0; i < count; i++) {
            sum     += (i - middle) * (pulses[i] - pulses[0] - mean);
            squares += (i - middle) * (i - middle);
        }
        const double length = sum / squares;
        for (size_t i = 0; i < count; i++) {
            if (std::fabs(pulses[i] - pulses[0] - mean - (i - middle) * length) > MAX_WANDER_US) return 0.0;
        }
        return length;
    }

    // nullptr and errorPpm (positive: transmits too high), or why there is no result.
    inline const char* compute(const std::vector<double>& longUs, const std::vector<double>& shortUs,
                               double secondBefore, double secondAfter, double& errorPpm) {
        if (longUs.size() < PAIRS || shortUs.size() < PAIRS) return "frames missing";
        if (secondBefore <= 0.0 || secondAfter <= 0.0) return "no GNSS pulses";
        if (std::fabs(secondAfter - secondBefore) > MAX_DRIFT_PPM) return "ESP32 clock not stable";
        if (spread(longUs) > MAX_SPREAD_US || spread(shortUs) > MAX_SPREAD_US) return "durations not repeatable";
        const double second     = (secondBefore + secondAfter) / 2.0;
        const double measured   = (median(longUs) - median(shortUs)) * 1000000.0 / second;
        const double error      = (DIFFERENCE_US / measured - 1.0) * 1000000.0;     // longer symbols: lower carrier
        if (!(std::fabs(error) <= MAX_ERROR_PPM)) return "result out of range";
        errorPpm = error;
        return nullptr;
    }

    // The frequency offset is the receiver minus the transmitter.
    inline int transmitterErrorHz(double receiverErrorPpm, double frequencyHz, int offsetHz) {
        return int(std::lround(receiverErrorPpm * frequencyHz / 1000000.0)) - offsetHz;
    }

}

#endif
