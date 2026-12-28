#include "remote_config.h"
#include "configuration.h"
#include <cstdio>
#include <string>

Configuration Config;
namespace LoRa_Utils {
    int validPower(int requested) { return requested > 20 ? 20 : requested; }
    bool validFrequency(long hertz) { return hertz >= 137000000 && hertz <= 525000000; }   // SX1278
}
// A 4.0 V battery, monitored on the internal input
namespace BATTERY_Utils {
    bool settingsWouldSleep() {
        return Config.battery.monitorInternalVoltage && 4.0 < Config.battery.internalSleepVoltage + 0.1;
    }
}

static int failures = 0;

static void expect(const std::string& input, const std::string& answer) {
    const std::string got = REMOTE_CONFIG::process(input);
    if (got != answer) {
        std::printf("FAIL %s -> \"%s\", expected \"%s\"\n", input.c_str(), got.c_str(), answer.c_str());
        failures++;
    }
}

static void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); failures++; }
}

int main() {
    Config.loramodule.txFormat = 0;
    Config.loramodule.rxFreq = 433775000;
    Config.loramodule.power = 20;
    REMOTE_CONFIG::captureBootLink();

    // Integers, names case-insensitive
    expect("LORA.TXFORMAT,?", "lora.txFormat=0");
    expect("lora.txformat,2", "lora.txFormat=2");
    expect("LORA.TXFORMAT,3", "lora.txFormat=3");      // LACF, experimental
    expect("LORA.TXFORMAT,4", "CFG RANGE");
    expect("LORA.TXFORMAT,1X", "CFG VALUE");
    expect("LORA.TXFORMAT,", "CFG VALUE");
    expect("LORA.TXFORMAT", "CFG SYNTAX");
    expect("WIFI.AP,1", "CFG UNKNOWN");
    check(Config.loramodule.txFormat == 3, "txFormat kept at 3");

    // Excluded settings
    expect("APRS_IS.PASSCODE,1", "CFG UNKNOWN");
    expect("CALLSIGN,F4XXX", "CFG UNKNOWN");
    expect("WEBADMIN.PASSWORD,X", "CFG UNKNOWN");
    expect("REMOTEMANAGEMENT.MANAGERS,X", "CFG UNKNOWN");

    // Booleans and floats
    expect("BEACON.SENDVIARF,1", "beacon.sendViaRF=1");
    expect("BEACON.SENDVIARF,2", "CFG RANGE");
    expect("BEACON.LATITUDE,43.1347", "beacon.latitude=43.1347");
    expect("BEACON.LONGITUDE,-1.5", "beacon.longitude=-1.5");
    expect("BEACON.LATITUDE,91", "CFG RANGE");
    expect("NTP.GMTCORRECTION,1", "ntp.gmtCorrection=1");

    // Text keeps its case; uppercased fields are uppercased
    expect("BEACON.COMMENT,Le Carla Bayle", "beacon.comment=Le Carla Bayle");
    expect("BEACON.COMMENT+, 09", "beacon.comment=Le Carla Bayle 09");
    expect("BEACON.PATH,wide1-1", "beacon.path=WIDE1-1");
    expect("BEACON.SYMBOL,", "CFG LENGTH");
    expect("BEACON.SYMBOL,ab", "CFG LENGTH");
    expect("BEACON.TXFORMAT+,1", "CFG UNKNOWN");
    expect("LORA.TXFORMAT+,1", "CFG SYNTAX");

    // Long text: answer with length and fingerprint, read by offset
    expect("BEACON.COMMENT,0123456789012345678901234567890123456789", "beacon.comment=0123456789012345678901234567890123456789");
    const std::string longAnswer = REMOTE_CONFIG::process("BEACON.COMMENT+,ABCDEFGHIJ");
    check(longAnswer.find("beacon.comment LEN=50 FNV=") == 0, "long answer header");
    check(longAnswer.size() <= 67, "long answer fits a message");
    const std::string atOffset = REMOTE_CONFIG::process("BEACON.COMMENT,?40");
    check(atOffset.size() >= 10 && atOffset.substr(atOffset.size() - 10) == "ABCDEFGHIJ", "read from offset");
    check(Config.beacon.comment == "0123456789012345678901234567890123456789ABCDEFGHIJ", "comment value");

    // Side effects of the WebUI form
    Config.beacon.symbol = "#";
    expect("WXSENSOR.ACTIVE,1", "wxsensor.active=1");
    check(Config.beacon.symbol == "_", "weather symbol set");

    // Short names
    expect("TXFORMAT,1", "lora.txFormat=1");
    expect("TIMEOUT,1", "CFG UNKNOWN");          // display.timeout and wifi.autoAP.timeout
    expect("LORA.TIMEOUT,1", "CFG UNKNOWN");

    // Radio link settings are staged, not applied
    Config.loramodule.rxActive = true;
    REMOTE_CONFIG::captureBootLink();
    check(!REMOTE_CONFIG::linkChanged(), "link unchanged");
    expect("LORA.RXFREQ,433900000", "lora.rxFreq=433900000 LINK AFTER COMMIT+RESTART");
    expect("LORA.RXACTIVE,0", "CFG UNKNOWN");
    check(Config.loramodule.rxFreq == 433775000 && Config.loramodule.rxActive, "running link untouched");
    check(REMOTE_CONFIG::linkStaged(), "link staged");
    expect("LORA.RXFREQ,?", "lora.rxFreq=433900000 LINK AFTER COMMIT+RESTART");
    expect("TXFORMAT,2", "lora.txFormat=2");     // not a link setting: applied now
    check(Config.loramodule.txFormat == 2, "txFormat applied");
    LoraModule running;
    REMOTE_CONFIG::applyStagedLink(running);
    check(Config.loramodule.rxFreq == 433900000 && Config.loramodule.rxActive, "file gets staged link");
    check(Config.loramodule.txFormat == 2, "file keeps txFormat");
    REMOTE_CONFIG::restoreRunningLink(running);
    check(Config.loramodule.rxFreq == 433775000 && Config.loramodule.rxActive, "running link restored");
    check(Config.loramodule.txFormat == 2, "txFormat kept after restore");
    expect("LORA.POWER,30", "lora.power=20 LINK AFTER COMMIT+RESTART");

    // A frequency the chip cannot tune is refused, the staged value stays
    expect("LORA.RXFREQ,868000000", "CFG RANGE");
    expect("LORA.TXFREQ,525000001", "CFG RANGE");
    expect("LORA.RXFREQ,?", "lora.rxFreq=433900000 LINK AFTER COMMIT+RESTART");

    // Whatever the order, no battery setting can put the station to sleep
    Config.battery.monitorInternalVoltage = false;
    Config.battery.internalSleepVoltage = 3.0;
    expect("BATTERY.INTERNALSLEEPVOLTAGE,20", "battery.internalSleepVoltage=20");
    expect("BATTERY.MONITORINTERNALVOLTAGE,1", "CFG REFUSED, STATION WOULD SLEEP");
    check(!Config.battery.monitorInternalVoltage, "monitoring left off");
    expect("BATTERY.INTERNALSLEEPVOLTAGE,3.5", "battery.internalSleepVoltage=3.5");
    expect("BATTERY.MONITORINTERNALVOLTAGE,1", "battery.monitorInternalVoltage=1");
    expect("BATTERY.INTERNALSLEEPVOLTAGE,4", "CFG REFUSED, STATION WOULD SLEEP");
    expect("BATTERY.INTERNALSLEEPVOLTAGE,?", "battery.internalSleepVoltage=3.5");
    expect("BATTERY.INTERNALSLEEPVOLTAGE,NAN", "CFG RANGE");

    std::printf(failures ? "%d failure(s)\n" : "all remote_config tests passed\n", failures);
    return failures ? 1 : 0;
}
