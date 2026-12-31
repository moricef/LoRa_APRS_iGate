// Every signed remote command against every radio fault, with the production
// authentication, query and signing key code. After each fault the command
// must have been executed once, or not at all, and a repetition must bring its
// answer. A command that remote_auth.cpp accepts and that is missing here
// makes the test fail.
#include "configuration.h"
#include "ota_signing.h"
#include "query_utils.h"
#include "remote_auth.h"
#include "remote_config.h"
#include "rf_test.h"
#include "station_utils.h"
#include "local_message_gate.h"
#include <mbedtls/md.h>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <regex>
#include <set>
#include <vector>

Configuration Config;
std::vector<LastHeardStation> lastHeardStations;
int rssi, freqOffset;
float snr;
bool shouldSleepLowVoltage, saveNewDigiEcoModeConfig, pendingTxOff, pendingRestart;
String versionNumber = "test";
uint32_t hostMillis = 100000;

static int executed;            // times the command had its effect
static bool diskFull;
static std::string slotKey[2];
static uint8_t slotId[2];
static OTA_SIGNING::Policy policyNow;

bool Configuration::writeFile() { ++executed; return !diskFull; }
std::string REMOTE_CONFIG::process(const std::string&) { ++executed; return "CFG done"; }
std::string REMOTE_CONFIG::confirm() { ++executed; return "CFG CONFIRMED"; }
static int commitFailures;
void REMOTE_CONFIG::commitFailed() { ++commitFailures; }
String RF_TEST::process(const String&) { ++executed; return "TEST started"; }
OTA_SIGNING::Policy OTA_SIGNING::policy() { return policyNow; }
bool OTA_SIGNING::setRequired(bool on) { ++executed; policyNow = on ? Policy::Required : Policy::Optional; return true; }
const char* OTA_SIGNING::setKey(unsigned s, uint8_t id, const String& k) {
    if (!slotKey[s].empty()) return "slot not empty";
    ++executed; slotKey[s] = k.value; slotId[s] = id; return nullptr;
}
bool OTA_SIGNING::clearKey(unsigned s) { ++executed; slotKey[s].clear(); return true; }
OTA_SIGNING::Slot OTA_SIGNING::slotState(unsigned s) { return slotKey[s].empty() ? Slot::Empty : Slot::Installed; }
String OTA_SIGNING::fingerprint(unsigned s) { return slotKey[s].empty() ? "" : "abcdef"; }
uint8_t OTA_SIGNING::keyId(unsigned s) { return slotId[s]; }

static int failures, cases;
static void check(bool ok, const std::string& what) {
    ++cases;
    if (!ok) { ++failures; std::cout << "FAIL " << what << "\n"; }
}

static std::string base64Url(const uint8_t* data, size_t n) {
    static const char* set = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    uint32_t acc = 0; int bits = 0;
    for (size_t i = 0; i < n; ++i) {
        acc = (acc << 8) | data[i]; bits += 8;
        while (bits >= 6) { bits -= 6; out += set[(acc >> bits) & 63]; }
    }
    if (bits) out += set[(acc << (6 - bits)) & 63];
    return out;
}

// Signs as the controller does (independent of remote_auth.cpp).
static std::string envelope(uint64_t counter, const std::string& command) {
    const std::vector<uint8_t> key(32, 0);
    std::string m = "LORA-APRS-RC\x01";
    auto text = [&](const std::string& s) { m += char(s.size() >> 8); m += char(s.size()); m += s; };
    text("CTRL-1"); text("PINAL"); m += 'A';
    for (int s = 56; s >= 0; s -= 8) m += char(counter >> s);
    text(command);
    uint8_t tag[32];
    mbedtls_md_hmac(mbedtls_md_info_from_type(0), key.data(), 32, reinterpret_cast<const uint8_t*>(m.data()), m.size(), tag);
    return "!RC1:A:" + std::string(REMOTE_AUTH::base36(counter).c_str()) + ":" + command + ":" + base64Url(tag, 12);
}

// The station as aprs_is_utils.cpp drives it: gate, then query. "" = silence.
static LocalMessageGate gate;
static std::string receive(const std::string& text) {
    gate.beginReception();
    if (!gate.claim("CTRL-1", text, true, hostMillis).executeQuery) return "";
    const std::string packet = QUERY_Utils::process(text, "CTRL-1", false, false, "PINAL").value;
    const auto at = packet.find("::");
    return at == std::string::npos ? "" : packet.substr(at + 12, packet.rfind(" *") - at - 12);
}

int main() {
    struct Command { std::string text, answer; int effect; std::function<void()> before; };
    auto none = [] {};
    const std::string a(22, 'A'), b(21, 'B');
    auto empty = [] { slotKey[0].clear(); policyNow = OTA_SIGNING::Policy::Optional; };
    auto installed = [] { slotKey[0] = "x"; slotId[0] = 1; policyNow = OTA_SIGNING::Policy::Optional; };
    auto stateOf = [](bool on) { return [on] { Config.loramodule.txActive = on; Config.rxtEnabled = on; pendingTxOff = false; }; };
    const std::vector<Command> commands = {
        {"TX=ON", "TX=ON", 0, stateOf(false)}, {"TX=OFF", "TX=OFF", 0, stateOf(true)},
        {"EM=ON", "DigiEcoMode:ON", 0, [] { Config.digi.ecoMode = 0; }},
        {"EM=OFF", "DigiEcoMode:OFF", 0, [] { Config.digi.ecoMode = 1; }},
        {"RXT=ON", "RXT=ON", 0, stateOf(false)}, {"RXT=OFF", "RXT=OFF", 0, stateOf(true)}, {"RXT=?", "RXT=ON", 0, stateOf(true)},
        {"COMMIT", "New Config Saved", 1, none}, {"RESTART", "Restarting", 0, none},
        {"CFG=beacon.comment,x", "CFG done", 1, none}, {"CFG=CONFIRM", "CFG CONFIRMED", 1, none},
        {"TEST=START", "TEST started", 1, none},
        {"KEY=?", "KEY 1=- 2=- OPTIONAL", 0, empty},
        {"KEY=1,1,A," + a, "KEY 1 PART A OK", 0, empty},
        {"KEY=1,1,B," + b, "KEY SAVED 1 1 abcdef", 1, empty},
        {"KEY=1,CLEAR", "KEY 1=- 2=-", 1, installed}, {"KEY=REQUIRED,1", "KEY REQUIRED", 1, installed},
    };
    REMOTE_AUTH::setSecret(base64Url(std::vector<uint8_t>(32, 0).data(), 32));
    uint64_t counter = 100;

    for (const Command& c : commands) {
        const bool partB = c.text.find(",B,") != std::string::npos;
        auto start = [&] {
            hostMillis += 60000;
            Config.loramodule.txActive = true;
            c.before();
            if (partB) receive(envelope(++counter, "KEY=1,1,A," + a));
            executed = 0;
        };
        // Request lost: the next attempt is the first one received.
        start();
        std::string sent = envelope(++counter, c.text);
        hostMillis += 30000;
        check(receive(sent) == c.answer && executed == c.effect, c.text + ": request lost");

        // Request received twice, the second time through another relay.
        start(); sent = envelope(++counter, c.text);
        check(receive(sent) == c.answer, c.text + ": first copy");
        hostMillis += 5000;
        check(receive(sent).empty() && executed == c.effect, c.text + ": second copy");

        // Answer lost: each repetition brings it back, nothing runs again.
        for (int n = 0; n < 3; ++n) {
            hostMillis += 30000;
            check(receive(sent) == c.answer && executed == c.effect, c.text + ": answer lost, repetition");
        }

        // Answer lost and the operator sends a new command.
        if (partB) {
            hostMillis += 30000;
            check(receive(envelope(++counter, c.text)) == c.answer && executed == c.effect, c.text + ": sent anew");
        }

        // Late: a newer command was executed in the meantime.
        start();
        const std::string late = envelope(++counter, c.text);
        check(receive(envelope(++counter, "RXT=?")).rfind("RXT=", 0) == 0, c.text + ": newer command");
        c.before();
        check(receive(late) == c.answer && executed == c.effect, c.text + ": late request");

        // Altered on the way: refused, not executed, the intact copy still works.
        start(); sent = envelope(++counter, c.text);
        std::string altered = sent;
        altered.back() = altered.back() == 'A' ? 'B' : 'A';
        check(receive(altered) == "AUTH FAILED" && executed == 0, c.text + ": altered");
        check(receive(sent) == c.answer && executed == c.effect, c.text + ": intact copy");

        // Controller counter far behind: it is told where to resume.
        start();
        const uint64_t highest = counter;
        check(receive(envelope(highest - 64, c.text)).rfind("RCC " + std::string(REMOTE_AUTH::base36(highest).c_str()) + " ", 0) == 0 &&
              executed == 0, c.text + ": counter behind");
    }

    // A failed save is not announced as saved, and a repetition says the same.
    diskFull = true;
    hostMillis += 60000;
    const std::string commit = envelope(++counter, "COMMIT");
    check(receive(commit) == "WRITE FAILED, NOT SAVED" && commitFailures == 1, "COMMIT: write failure");
    hostMillis += 30000;
    check(receive(commit) == "WRITE FAILED, NOT SAVED" && commitFailures == 1, "COMMIT: write failure repeated");

    // Every command accepted by remote_auth.cpp is in the table above; OTA
    // commands go through rf_ota.cpp and are covered by Graywolf's test.
    std::ifstream file("../../src/remote_auth.cpp");
    const std::string source((std::istreambuf_iterator<char>(file)), {});
    const auto from = source.find("bool allowedCommand("), to = source.find("\n}\n", from);
    check(from != std::string::npos && to != std::string::npos, "allowedCommand() not found");
    const std::string body = source.substr(from, to - from);
    const std::regex name("command(?: == |\\.startsWith\\()\"([^\"]+)\"");
    int accepted = 0;
    for (std::sregex_iterator i(body.begin(), body.end(), name), end; i != end; ++i, ++accepted) {
        const std::string text = (*i)[1];
        bool known = false;
        for (const Command& c : commands) known |= c.text.rfind(text, 0) == 0;
        check(known, "command without fault cases: " + text);
    }
    check(accepted >= 10, "commands of allowedCommand() not read");
    std::cout << (failures ? "commands: FAILED, " : "commands: all faults passed, ") << cases << " checks\n";
    return failures ? 1 : 0;
}
