#ifndef RF_TEST_ENGINE_H_
#define RF_TEST_ENGINE_H_

#include <cstdint>
#include <cstdio>
#include <string>

// Time-limited transmission test, for finding out whether a station disturbs
// other equipment on its site. Portable logic: no radio, no Arduino.
//
//   TEST=BURST                            5 s on, 10 s off, 30 s in total
//   TEST=BURST,<on>,<off>,<total>         seconds
//   TEST=BURST,<on>,<off>,<total>,<kHz>,<bandwidth kHz>,<SF>
//                                         on another radio setting
//   TEST=STOP                             stop now
//   TEST=?                                state and seconds left
//
// The station ends the test by itself: nothing received can extend it, and
// nothing is stored, so a restart never resumes it. It listens during the
// silences, on its service setting, which is when TEST=STOP can reach it.
// With a silence shorter than minimumOff() nothing can stop it from afar.
namespace RF_TEST {

constexpr uint32_t kMaxTotalSeconds   = 300;
constexpr uint32_t kMaxOnSeconds      = 10;     // continuous transmission
constexpr uint32_t kMaxShiftHz        = 10000000;   // from the service frequency: antenna and typing errors
constexpr uint32_t kDefaultOn         = 5;
constexpr uint32_t kDefaultOff        = 10;
constexpr uint32_t kDefaultTotal      = 30;
constexpr uint32_t kStartTimeoutMs    = 60000;  // the answer could not be sent
constexpr size_t   kFrameBytes        = 48;
constexpr size_t   kLongFrameBytes    = 255;    // fast settings: fewer gaps between frames
constexpr size_t   kCommandBytes      = 110;    // signed command in a relayed APRS message

// "<", 0xFF, then a type that no receiver decodes: neither text (01), native
// (02), LACF (03), OTA route (7D) nor OTA (7E). Stations drop such a frame,
// so it is never repeated nor sent to APRS-IS.
constexpr uint8_t  kFrameType         = 0x7C;

// Semtech formula, explicit header, CRC on, 8 preamble symbols; low data
// rate optimisation from 16 ms per symbol, as RadioLib does.
inline uint32_t airtimeMs(uint8_t sf, uint32_t bandwidthHz, uint8_t codingRate, size_t bytes) {
    if (bandwidthHz == 0 || sf < 5 || sf > 12) return 0;
    const uint64_t symbolUs = (uint64_t(1) << sf) * 1000000ULL / bandwidthHz;
    const int lowRate = symbolUs >= 16000 ? 2 : 0;
    const int bits = 8 * int(bytes) - 4 * sf + 28 + 16;
    const int perBlock = 4 * (sf - lowRate);
    const int blocks = bits > 0 ? (bits + perBlock - 1) / perBlock : 0;
    const uint64_t quarterSymbols = (8 + blocks * codingRate) * 4 + 8 * 4 + 17;
    return uint32_t((quarterSymbols * symbolUs / 4 + 999) / 1000);
}

inline size_t frameBytes(uint8_t sf, uint32_t bandwidthHz, uint8_t codingRate) {
    const uint32_t ms = airtimeMs(sf, bandwidthHz, codingRate, kLongFrameBytes);
    return ms > 0 && ms <= 500 ? kLongFrameBytes : kFrameBytes;
}

struct Radio {
    uint32_t frequencyHz = 0, bandwidthHz = 0;      // 0: service setting
    uint8_t  sf = 0;
    bool custom() const { return frequencyHz != 0; }
};
constexpr uint8_t kCustomCodingRate = 5;

struct Plan {
    uint32_t on = kDefaultOn, off = kDefaultOff, total = kDefaultTotal;     // seconds
    Radio radio;
};

// Fixed content: callsign, tactical name, frame number.
inline std::string frame(const std::string& callsign, const std::string& tactical, uint32_t number,
                         size_t bytes = kFrameBytes) {
    std::string out = "<\xff";
    out += char(kFrameType);
    out += callsign.substr(0, 9);
    if (!tactical.empty()) out += " " + tactical.substr(0, 9);
    out += " RF TEST " + std::to_string(number) + " ";
    while (out.size() < bytes) out += 'U';
    return out;
}

class Engine {
public:
    enum State { IDLE, ARMED, BURST, SILENCE };

    // Air times on the service profile: one test frame as transmitted, one
    // signed command as received. While idle only.
    void setAirtimes(uint32_t testFrameMs, uint32_t commandMs, size_t testFrameBytes = kFrameBytes) {
        serviceFrameMs = testFrameMs;
        serviceBytes = testFrameBytes;
        commandMs_ = commandMs;
    }

    // Whether the board can transmit on a radio setting.
    void setRadioCheck(uint32_t serviceFrequencyHz, bool (*supported)(const Radio&)) {
        serviceHz = serviceFrequencyHz;
        radioSupported = supported;
    }

    // Shortest silence in which a relayed command arrives whole although its
    // sender does not know when the silence begins. Shorter ones are allowed
    // on request, never by default.
    uint32_t minimumOff() const { return (2 * commandMs_ + 1000 + 999) / 1000; }

    bool busy() const { return state != IDLE; }
    bool transmitting() const { return state == BURST; }

    // argument: the text after "TEST=". refusal: why a test may not start
    // now (OTA, eco mode, TX off), or nullptr.
    std::string process(const std::string& argument, uint32_t now, const char* refusal) {
        const std::string text = upper(argument);
        if (text == "?") return status(now);
        if (text == "STOP") {
            if (!busy()) return "TEST NOT RUNNING";
            finish("stopped");
            return "TEST STOPPED";
        }
        if (text != "BURST" && text.compare(0, 6, "BURST,") != 0) return "TEST BAD COMMAND";
        if (busy()) return status(now);
        Plan next;
        if (text == "BURST") {
            if (next.off < minimumOff()) next.off = minimumOff();
        } else if (!parse(text.substr(6), next)) {
            return "TEST BAD COMMAND";
        }
        if (next.total > kMaxTotalSeconds) return "TEST MAX TOTAL=" + std::to_string(kMaxTotalSeconds);
        if (next.on == 0 || next.off == 0 || next.on > next.total) return "TEST BAD COMMAND";
        if (next.on > kMaxOnSeconds) return "TEST MAX ON=" + std::to_string(kMaxOnSeconds);
        uint32_t nextMs = serviceFrameMs;
        size_t nextBytes = serviceBytes;
        if (next.radio.custom()) {
            const Radio& r = next.radio;
            const uint32_t shift = r.frequencyHz > serviceHz ? r.frequencyHz - serviceHz : serviceHz - r.frequencyHz;
            if (shift > kMaxShiftHz) return "TEST MAX SHIFT=" + std::to_string(kMaxShiftHz / 1000000) + "MHZ";
            if (!radioSupported || !radioSupported(r)) return "TEST BAD RADIO";
            nextBytes = RF_TEST::frameBytes(r.sf, r.bandwidthHz, kCustomCodingRate);
            nextMs = airtimeMs(r.sf, r.bandwidthHz, kCustomCodingRate, nextBytes);
        }
        if (next.on * 1000 < nextMs) return "TEST MIN ON=" + std::to_string((nextMs + 999) / 1000);
        if (refusal) return refusal;
        plan = next;
        frameMs = nextMs;
        bytes = nextBytes;
        state = ARMED;
        since = quietSince = now;
        frames = 0;
        wasAnswering = false;
        return "TEST BURST " + std::to_string(plan.on) + "/" + std::to_string(plan.off) +
               " TOTAL=" + std::to_string(plan.total) +
               (plan.off < minimumOff() ? " NO REMOTE STOP" : "");
    }

    std::string status(uint32_t now) const {
        if (state == IDLE) return "TEST OFF";
        if (state == ARMED) return "TEST STARTING";
        return "TEST ON LEFT=" + std::to_string(secondsLeft(now)) + " FRAMES=" + std::to_string(frames);
    }

    // true: transmit one test frame now, then call sent().
    // answering: an answer is queued. receiving: a frame is being received.
    bool poll(uint32_t now, bool answering, bool receiving) {
        if (state == IDLE) return false;
        // Transmitting blocks the caller: the pass that finds the queue empty
        // is the first one after the last answer has left.
        const bool answered = answering || wasAnswering;
        wasAnswering = answering;
        if (state == ARMED) {
            if (now - since >= kStartTimeoutMs) { finish("not started"); return false; }
            if (answered || receiving) { quietSince = now; return false; }
            // A relay repeats the answer first.
            if (now - quietSince < commandMs_ + 2000) return false;
            startedAt = since = now;
            state = BURST;
            return fits(now);
        }
        if (now - startedAt >= plan.total * 1000) { finish("complete"); return false; }
        if (state == BURST) {
            if (now - since + frameMs <= plan.on * 1000 && fits(now)) return true;
            state = SILENCE;
            since = now;
            return false;
        }
        // The station cannot hear while it answers: a whole silence follows,
        // so that the next command still finds it listening.
        if (answered) { since = now; return false; }
        if (now - since < plan.off * 1000 || receiving) return false;
        if (!fits(now)) return false;       // the end is near: stay silent
        state = BURST;
        since = now;
        return true;
    }

    void sent(bool ok) {
        if (state != BURST) return;
        if (ok) ++frames;
        else finish("radio error");
    }

    void stop(const char* reason) { if (busy()) finish(reason); }

    uint32_t frameNumber() const { return frames + 1; }
    uint32_t framesSent() const { return frames; }
    size_t frameSize() const { return bytes; }
    const Radio& radio() const { return plan.radio; }
    const char* lastEnd() const { return end; }

private:
    State state = IDLE;
    Plan plan;
    uint32_t frameMs = 0, commandMs_ = 0, serviceFrameMs = 0, serviceHz = 0;
    size_t bytes = kFrameBytes, serviceBytes = kFrameBytes;
    bool (*radioSupported)(const Radio&) = nullptr;
    uint32_t since = 0, quietSince = 0, startedAt = 0, frames = 0;
    bool wasAnswering = false;
    const char* end = "none";

    void finish(const char* reason) { state = IDLE; end = reason; }

    bool fits(uint32_t now) const { return now - startedAt + frameMs <= plan.total * 1000; }

    uint32_t secondsLeft(uint32_t now) const {
        const uint32_t elapsed = now - startedAt, total = plan.total * 1000;
        return elapsed >= total ? 0 : (total - elapsed + 999) / 1000;
    }

    static std::string upper(std::string text) {
        for (char& c : text) if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        return text;
    }

    // Three numbers of one to three digits, then none or all of the radio
    // setting: frequency (up to seven digits), bandwidth, SF.
    static bool parse(const std::string& text, Plan& out) {
        uint32_t values[6] = {};
        size_t at = 0;
        int count = 3;
        for (int i = 0; i < count; ++i) {
            size_t digits = 0;
            while (at < text.size() && text[at] >= '0' && text[at] <= '9') {
                values[i] = values[i] * 10 + uint32_t(text[at++] - '0');
                if (++digits > (i == 3 ? 7U : 3U)) return false;
            }
            if (digits == 0) return false;
            if (i == 2 && at < text.size()) count = 6;
            if (i < count - 1 && (at >= text.size() || text[at++] != ',')) return false;
        }
        if (at != text.size()) return false;
        out.on = values[0]; out.off = values[1]; out.total = values[2];
        if (count == 6) {
            const uint32_t khz = values[4];
            if (values[3] == 0 || (khz != 62 && khz != 125 && khz != 250 && khz != 500) ||
                values[5] < 5 || values[5] > 12) return false;
            out.radio.frequencyHz = values[3] * 1000;
            out.radio.bandwidthHz = khz == 62 ? 62500 : khz * 1000;
            out.radio.sf = uint8_t(values[5]);
        }
        return true;
    }
};

}

#endif
