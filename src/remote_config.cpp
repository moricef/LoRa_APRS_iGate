#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "remote_config.h"
#include "configuration.h"

extern Configuration Config;

namespace LoRa_Utils { int validPower(int requested); bool validFrequency(long hertz); }
namespace BATTERY_Utils { bool settingsWouldSleep(); }

namespace REMOTE_CONFIG {

    namespace {

        enum class Kind { Int, Long, Bool, Float, Double, Text };

        constexpr uint8_t kUpper = 1;   // stored uppercased
        constexpr uint8_t kLink  = 2;   // radio link setting
        constexpr uint8_t kSleep = 4;   // can put the station into low battery sleep

        struct Setting {
            const char* name;
            Kind        kind;
            void*       value;
            double      minimum;        // numbers: range; text: unused
            double      maximum;        // numbers: range; text: maximum length
            uint8_t     flags;
        };

        // Answers must fit an APRS message (67 characters).
        constexpr size_t kAnswerText = 40;
        constexpr size_t kAnswerMax  = 62;

        // lora.rxActive and lora.txActive are not reachable: switching
        // reception off would cut every LoRa command, CFG=CONFIRM included,
        // and TX= already switches transmission.
        const Setting* table(size_t& count) {
            static const Setting settings[] = {
                // Station
                { "tacticalCallsign",               Kind::Text,   &Config.tacticalCallsign, 0, 9, kUpper },
                { "personalNote",                   Kind::Text,   &Config.personalNote, 0, 120, 0 },
                { "blacklist",                      Kind::Text,   &Config.blacklist, 0, 200, kUpper },
                { "startupDelay",                   Kind::Int,    &Config.startupDelay, 0, 3600, 0 },
                { "other.rememberStationTime",      Kind::Int,    &Config.rememberStationTime, 1, 1440, 0 },
                { "other.rebootMode",               Kind::Bool,   &Config.rebootMode, 0, 1, 0 },
                { "other.rebootModeTime",           Kind::Int,    &Config.rebootModeTime, 0, 10080, 0 },
                { "rxtEnabled",                     Kind::Bool,   &Config.rxtEnabled, 0, 1, 0 },
                // Beacon
                { "beacon.latitude",                Kind::Double, &Config.beacon.latitude, -90, 90, 0 },
                { "beacon.longitude",               Kind::Double, &Config.beacon.longitude, -180, 180, 0 },
                { "beacon.comment",                 Kind::Text,   &Config.beacon.comment, 0, 120, 0 },
                { "beacon.interval",                Kind::Int,    &Config.beacon.interval, 1, 1440, 0 },
                { "beacon.overlay",                 Kind::Text,   &Config.beacon.overlay, 1, 1, 0 },
                { "beacon.symbol",                  Kind::Text,   &Config.beacon.symbol, 1, 1, 0 },
                { "beacon.path",                    Kind::Text,   &Config.beacon.path, 0, 40, kUpper },
                { "beacon.sendViaAPRSIS",           Kind::Bool,   &Config.beacon.sendViaAPRSIS, 0, 1, 0 },
                { "beacon.sendViaRF",               Kind::Bool,   &Config.beacon.sendViaRF, 0, 1, 0 },
                { "beacon.beaconFreq",              Kind::Int,    &Config.beacon.beaconFreq, 0, 1, 0 },
                { "beacon.statusActive",            Kind::Bool,   &Config.beacon.statusActive, 0, 1, 0 },
                { "beacon.statusPacket",            Kind::Text,   &Config.beacon.statusPacket, 0, 62, 0 },
                { "beacon.gpsActive",               Kind::Bool,   &Config.beacon.gpsActive, 0, 1, 0 },
                { "beacon.ambiguityLevel",          Kind::Int,    &Config.beacon.ambiguityLevel, 0, 3, 0 },
                // APRS-IS (the passcode is not reachable)
                { "aprs_is.active",                 Kind::Bool,   &Config.aprs_is.active, 0, 1, 0 },
                { "aprs_is.server",                 Kind::Text,   &Config.aprs_is.server, 1, 64, 0 },
                { "aprs_is.port",                   Kind::Int,    &Config.aprs_is.port, 1, 65535, 0 },
                { "aprs_is.filter",                 Kind::Text,   &Config.aprs_is.filter, 0, 120, 0 },
                { "aprs_is.messagesToRF",           Kind::Bool,   &Config.aprs_is.messagesToRF, 0, 1, 0 },
                { "aprs_is.objectsToRF",            Kind::Bool,   &Config.aprs_is.objectsToRF, 0, 1, 0 },
                // Digipeater
                { "digi.mode",                      Kind::Int,    &Config.digi.mode, 0, 3, 0 },
                { "digi.ecoMode",                   Kind::Int,    &Config.digi.ecoMode, 0, 2, 0 },
                { "digi.backupDigiMode",            Kind::Bool,   &Config.digi.backupDigiMode, 0, 1, 0 },
                { "digi.regionalAliases",           Kind::Text,   &Config.digi.regionalAliases, 0, 60, kUpper },
                { "digi.regionalMaxHops",           Kind::Int,    &Config.digi.regionalMaxHops, 1, 9, 0 },
                // LoRa
                { "lora.rxFreq",                    Kind::Long,   &Config.loramodule.rxFreq, 137000000, 1020000000, kLink },
                { "lora.rxSpreadingFactor",         Kind::Int,    &Config.loramodule.rxSpreadingFactor, 5, 12, kLink },
                { "lora.rxCodingRate4",             Kind::Int,    &Config.loramodule.rxCodingRate4, 5, 8, kLink },
                { "lora.rxSignalBandwidth",         Kind::Long,   &Config.loramodule.rxSignalBandwidth, 7800, 500000, kLink },
                { "lora.txFreq",                    Kind::Long,   &Config.loramodule.txFreq, 137000000, 1020000000, kLink },
                { "lora.txSpreadingFactor",         Kind::Int,    &Config.loramodule.txSpreadingFactor, 5, 12, kLink },
                { "lora.txCodingRate4",             Kind::Int,    &Config.loramodule.txCodingRate4, 5, 8, kLink },
                { "lora.txSignalBandwidth",         Kind::Long,   &Config.loramodule.txSignalBandwidth, 7800, 500000, kLink },
                { "lora.power",                     Kind::Int,    &Config.loramodule.power, 0, 30, kLink },
                { "lora.cadActive",                 Kind::Bool,   &Config.loramodule.cadActive, 0, 1, 0 },
                { "lora.txFormat",                  Kind::Int,    &Config.loramodule.txFormat, 0, 2, 0 },
                // Display
                { "display.alwaysOn",               Kind::Bool,   &Config.display.alwaysOn, 0, 1, 0 },
                { "display.timeout",                Kind::Int,    &Config.display.timeout, 0, 3600, 0 },
                { "display.turn180",                Kind::Bool,   &Config.display.turn180, 0, 1, 0 },
                // Battery
                { "battery.sendInternalVoltage",    Kind::Bool,   &Config.battery.sendInternalVoltage, 0, 1, 0 },
                { "battery.monitorInternalVoltage", Kind::Bool,   &Config.battery.monitorInternalVoltage, 0, 1, kSleep },
                { "battery.internalSleepVoltage",   Kind::Float,  &Config.battery.internalSleepVoltage, 0, 30, kSleep },
                { "battery.sendExternalVoltage",    Kind::Bool,   &Config.battery.sendExternalVoltage, 0, 1, 0 },
                { "battery.useExternalI2CSensor",   Kind::Bool,   &Config.battery.useExternalI2CSensor, 0, 1, kSleep },
                { "battery.externalVoltagePin",     Kind::Int,    &Config.battery.externalVoltagePin, 0, 48, kSleep },
                { "battery.voltageDividerR1",       Kind::Float,  &Config.battery.voltageDividerR1, 0, 10000000, kSleep },
                { "battery.voltageDividerR2",       Kind::Float,  &Config.battery.voltageDividerR2, 0, 10000000, kSleep },
                { "battery.monitorExternalVoltage", Kind::Bool,   &Config.battery.monitorExternalVoltage, 0, 1, kSleep },
                { "battery.externalSleepVoltage",   Kind::Float,  &Config.battery.externalSleepVoltage, 0, 30, kSleep },
                { "battery.sendVoltageAsTelemetry", Kind::Bool,   &Config.battery.sendVoltageAsTelemetry, 0, 1, 0 },
                // Weather sensor
                { "wxsensor.active",                Kind::Bool,   &Config.wxsensor.active, 0, 1, 0 },
                { "wxsensor.heightCorrection",      Kind::Int,    &Config.wxsensor.heightCorrection, -1000, 9000, 0 },
                { "wxsensor.temperatureCorrection", Kind::Float,  &Config.wxsensor.temperatureCorrection, -50, 50, 0 },
                // Syslog
                { "syslog.active",                  Kind::Bool,   &Config.syslog.active, 0, 1, 0 },
                { "syslog.server",                  Kind::Text,   &Config.syslog.server, 0, 64, 0 },
                { "syslog.port",                    Kind::Int,    &Config.syslog.port, 1, 65535, 0 },
                { "syslog.logBeaconOverTCPIP",      Kind::Bool,   &Config.syslog.logBeaconOverTCPIP, 0, 1, 0 },
                // TNC
                { "tnc.enableServer",               Kind::Bool,   &Config.tnc.enableServer, 0, 1, 0 },
                { "tnc.enableSerial",               Kind::Bool,   &Config.tnc.enableSerial, 0, 1, 0 },
                { "tnc.acceptOwn",                  Kind::Bool,   &Config.tnc.acceptOwn, 0, 1, 0 },
                { "tnc.aprsBridgeActive",           Kind::Bool,   &Config.tnc.aprsBridgeActive, 0, 1, 0 },
                { "tnc.kissProtocol",               Kind::Bool,   &Config.tnc.kissProtocol, 0, 1, 0 },
                // NTP
                { "ntp.server",                     Kind::Text,   &Config.ntp.server, 0, 64, 0 },
                { "ntp.gmtCorrection",              Kind::Float,  &Config.ntp.gmtCorrection, -14, 14, 0 },
                { "ntp.timezone",                   Kind::Text,   &Config.ntp.timezone, 0, 64, 0 },
                // MQTT (credentials are not reachable)
                { "mqtt.active",                    Kind::Bool,   &Config.mqtt.active, 0, 1, 0 },
                { "mqtt.server",                    Kind::Text,   &Config.mqtt.server, 0, 64, 0 },
                { "mqtt.topic",                     Kind::Text,   &Config.mqtt.topic, 0, 64, 0 },
                { "mqtt.port",                      Kind::Int,    &Config.mqtt.port, 1, 65535, 0 },
                { "mqtt.beaconOverMqtt",            Kind::Bool,   &Config.mqtt.beaconOverMqtt, 0, 1, 0 },
                // Wi-Fi access point fallback (its password is not reachable)
                { "wifi.autoAP.enabled",            Kind::Bool,   &Config.wifiAutoAP.enabled, 0, 1, 0 },
                { "wifi.autoAP.timeout",            Kind::Int,    &Config.wifiAutoAP.timeout, 0, 3600, 0 },
            };
            count = sizeof(settings) / sizeof(settings[0]);
            return settings;
        }

        bool sameName(const char* a, const std::string& b) {
            size_t i = 0;
            for (; a[i] && i < b.size(); i++) {
                char x = a[i], y = b[i];
                if (x >= 'a' && x <= 'z') x -= 32;
                if (y >= 'a' && y <= 'z') y -= 32;
                if (x != y) return false;
            }
            return a[i] == 0 && i == b.size();
        }

        const Setting* find(const std::string& name) {
            size_t count = 0;
            const Setting* settings = table(count);
            for (size_t i = 0; i < count; i++)
                if (sameName(settings[i].name, name)) return &settings[i];
            // Short form: the part after the last dot, when only one
            // setting has it (TXFORMAT for lora.txFormat).
            if (name.find('.') != std::string::npos) return nullptr;
            const Setting* match = nullptr;
            for (size_t i = 0; i < count; i++) {
                const char* dot = std::strrchr(settings[i].name, '.');
                if (!dot || !sameName(dot + 1, name)) continue;
                if (match) return nullptr;
                match = &settings[i];
            }
            return match;
        }

        bool parseNumber(const std::string& text, bool integer, double& out) {
            if (text.empty() || text.size() > 16) return false;
            char* end = nullptr;
            if (integer) {
                const long long value = std::strtoll(text.c_str(), &end, 10);
                out = static_cast<double>(value);
            } else {
                out = std::strtod(text.c_str(), &end);
            }
            return end && *end == 0 && end != text.c_str();
        }

        std::string formatNumber(double value, bool integer) {
            char text[32];
            if (integer) std::snprintf(text, sizeof text, "%lld", static_cast<long long>(value));
            else {
                std::snprintf(text, sizeof text, "%.6f", value);
                // Drop trailing zeros: 43.134700 -> 43.1347, 2.000000 -> 2
                char* dot = nullptr;
                for (char* p = text; *p; p++) if (*p == '.') dot = p;
                if (dot) {
                    char* last = text + std::strlen(text) - 1;
                    while (last > dot && *last == '0') *last-- = 0;
                    if (last == dot) *last = 0;
                }
            }
            return text;
        }

        // Radio link settings are staged: they are written to the file by
        // COMMIT and take effect at the restart, so that a wrong frequency
        // cannot cut the link before COMMIT.
        LoraModule staged{};
        bool       stagedActive = false;

        void* target(const Setting& s) {
            if (!(s.flags & kLink)) return s.value;
            if (!stagedActive) { staged = Config.loramodule; stagedActive = true; }
            const char* base = reinterpret_cast<const char*>(&Config.loramodule);
            return reinterpret_cast<char*>(&staged) + (static_cast<const char*>(s.value) - base);
        }

        const void* source(const Setting& s) {
            if (!(s.flags & kLink) || !stagedActive) return s.value;
            const char* base = reinterpret_cast<const char*>(&Config.loramodule);
            return reinterpret_cast<const char*>(&staged) + (static_cast<const char*>(s.value) - base);
        }

        double readNumber(const Setting& s) {
            const void* value = source(s);
            switch (s.kind) {
                case Kind::Int:    return *static_cast<const int*>(value);
                case Kind::Long:   return *static_cast<const long*>(value);
                case Kind::Bool:   return *static_cast<const bool*>(value) ? 1 : 0;
                case Kind::Float:  return *static_cast<const float*>(value);
                case Kind::Double: return *static_cast<const double*>(value);
                default:           return 0;
            }
        }

        void writeNumber(const Setting& s, double number) {
            void* value = target(s);
            switch (s.kind) {
                case Kind::Int:    *static_cast<int*>(value) = static_cast<int>(number); break;
                case Kind::Long:   *static_cast<long*>(value) = static_cast<long>(number); break;
                case Kind::Bool:   *static_cast<bool*>(value) = number != 0; break;
                case Kind::Float:  *static_cast<float*>(value) = static_cast<float>(number); break;
                case Kind::Double: *static_cast<double*>(value) = number; break;
                default: break;
            }
        }

        std::string readText(const Setting& s) {
            return std::string(static_cast<String*>(s.value)->c_str());
        }

        void writeText(const Setting& s, std::string value) {
            if (s.flags & kUpper)
                for (char& c : value) if (c >= 'a' && c <= 'z') c -= 32;
            *static_cast<String*>(s.value) = String(value.c_str());
        }

        // Same side effects as the WebUI form.
        void afterChange(const Setting& s) {
            if (s.value == &Config.loramodule.power) {
                int* power = static_cast<int*>(target(s));
                *power = LoRa_Utils::validPower(*power);
            }
            if (s.value == &Config.wxsensor.active && Config.wxsensor.active)
                Config.beacon.symbol = "_";
        }

        std::string textAnswer(const std::string& name, const std::string& value, size_t offset) {
            if (offset == 0 && value.size() <= kAnswerText) return name + "=" + value;
            char head[48];
            std::snprintf(head, sizeof head, " LEN=%u FNV=%08lX ", static_cast<unsigned>(value.size()),
                          static_cast<unsigned long>(fingerprint(value)));
            const std::string prefix = name + head + std::to_string(offset) + ":";
            const size_t room = prefix.size() < kAnswerMax ? kAnswerMax - prefix.size() : 0;
            return prefix + (offset < value.size() ? value.substr(offset, room) : "");
        }

        struct Link {
            bool rxActive; long rxFreq; int rxSF; int rxCR; long rxBW;
            long txFreq; int txSF; int txCR; long txBW; int power;
        };
        Link bootLink{};

        Link currentLink() {
            const auto& l = stagedActive ? staged : Config.loramodule;
            return { l.rxActive, l.rxFreq, l.rxSpreadingFactor, l.rxCodingRate4, l.rxSignalBandwidth,
                     l.txFreq, l.txSpreadingFactor, l.txCodingRate4, l.txSignalBandwidth, l.power };
        }

    }

    uint32_t fingerprint(const std::string& text) {
        uint32_t hash = 2166136261u;
        for (unsigned char c : text) { hash ^= c; hash *= 16777619u; }
        return hash;
    }

    void captureBootLink() { stagedActive = false; bootLink = currentLink(); }

    bool linkStaged() { return stagedActive && linkChanged(); }

    void applyStagedLink(LoraModule& saved) {
        saved = Config.loramodule;
        if (!stagedActive) return;
        Config.loramodule.rxActive          = staged.rxActive;
        Config.loramodule.rxFreq            = staged.rxFreq;
        Config.loramodule.rxSpreadingFactor = staged.rxSpreadingFactor;
        Config.loramodule.rxCodingRate4     = staged.rxCodingRate4;
        Config.loramodule.rxSignalBandwidth = staged.rxSignalBandwidth;
        Config.loramodule.txFreq            = staged.txFreq;
        Config.loramodule.txSpreadingFactor = staged.txSpreadingFactor;
        Config.loramodule.txCodingRate4     = staged.txCodingRate4;
        Config.loramodule.txSignalBandwidth = staged.txSignalBandwidth;
        Config.loramodule.power             = staged.power;
    }

    void restoreRunningLink(const LoraModule& saved) {
        // Keep running on the boot link until the restart; settings that
        // are not link settings keep their new value.
        Config.loramodule.rxActive          = saved.rxActive;
        Config.loramodule.rxFreq            = saved.rxFreq;
        Config.loramodule.rxSpreadingFactor = saved.rxSpreadingFactor;
        Config.loramodule.rxCodingRate4     = saved.rxCodingRate4;
        Config.loramodule.rxSignalBandwidth = saved.rxSignalBandwidth;
        Config.loramodule.txFreq            = saved.txFreq;
        Config.loramodule.txSpreadingFactor = saved.txSpreadingFactor;
        Config.loramodule.txCodingRate4     = saved.txCodingRate4;
        Config.loramodule.txSignalBandwidth = saved.txSignalBandwidth;
        Config.loramodule.power             = saved.power;
    }

    bool linkChanged() {
        const Link now = currentLink();
        return now.rxActive != bootLink.rxActive || now.rxFreq != bootLink.rxFreq ||
               now.rxSF != bootLink.rxSF || now.rxCR != bootLink.rxCR || now.rxBW != bootLink.rxBW ||
               now.txFreq != bootLink.txFreq || now.txSF != bootLink.txSF ||
               now.txCR != bootLink.txCR || now.txBW != bootLink.txBW || now.power != bootLink.power;
    }

    std::string process(const std::string& argument) {
        const size_t comma = argument.find(',');
        if (comma == std::string::npos) return "CFG SYNTAX";
        std::string name = argument.substr(0, comma);
        const std::string value = argument.substr(comma + 1);
        const bool append = !name.empty() && name.back() == '+';
        if (append) name.pop_back();

        const Setting* s = find(name);
        if (!s) return "CFG UNKNOWN";
        const std::string shown = s->name;

        if (s->kind == Kind::Text) {
            if (!value.empty() && value[0] == '?') {
                double offset = 0;
                if (value.size() > 1 && (!parseNumber(value.substr(1), true, offset) || offset < 0))
                    return "CFG VALUE";
                return textAnswer(shown, readText(*s), static_cast<size_t>(offset));
            }
            const std::string next = append ? readText(*s) + value : value;
            if (next.size() > static_cast<size_t>(s->maximum)) return "CFG LENGTH";
            if (!append && next.size() < static_cast<size_t>(s->minimum)) return "CFG LENGTH";
            writeText(*s, next);
            afterChange(*s);
            return textAnswer(shown, readText(*s), 0);
        }

        if (append) return "CFG SYNTAX";
        const bool integer = s->kind != Kind::Float && s->kind != Kind::Double;
        if (value != "?") {
            double parsed = 0;
            if (!parseNumber(value, integer, parsed)) return "CFG VALUE";
            if (!(parsed >= s->minimum && parsed <= s->maximum)) return "CFG RANGE";
            // The radio does not start on a frequency its chip refuses.
            if ((s->value == &Config.loramodule.rxFreq || s->value == &Config.loramodule.txFreq) &&
                !LoRa_Utils::validFrequency(static_cast<long>(parsed))) return "CFG RANGE";
            const double previous = readNumber(*s);
            writeNumber(*s, parsed);
            // A station that sleeps at every boot can no longer be reached.
            if ((s->flags & kSleep) && BATTERY_Utils::settingsWouldSleep()) {
                writeNumber(*s, previous);
                BATTERY_Utils::settingsWouldSleep();    // back to the previous divider
                return "CFG REFUSED, STATION WOULD SLEEP";
            }
            afterChange(*s);
        }
        std::string answer = shown + "=" + formatNumber(readNumber(*s), integer);
        if ((s->flags & kLink) && linkChanged()) answer += " LINK AFTER COMMIT+RESTART";
        return answer;
    }

}
