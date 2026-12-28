#include "rf_test.h"
#include "rf_test_engine.h"
#include "aprs_is_utils.h"
#include "configuration.h"
#include "lora_utils.h"
#include "rf_ota.h"
#include "rf_route.h"
#include "station_utils.h"

extern Configuration                    Config;
extern bool                             isUpdatingOTA;
extern bool                             pendingTxOff;
extern bool                             pendingRestart;

namespace RF_TEST {

    static Engine engine;
    static bool   tuned = false;        // radio on the test setting, not listening

    static bool supported(const Radio& r) {
        labota::RadioProfile profile = LoRa_Utils::otaServiceProfile();
        profile.frequencyHz = r.frequencyHz;
        profile.bandwidthHz = r.bandwidthHz;
        profile.sf          = r.sf;
        profile.cr          = kCustomCodingRate;
        return LoRa_Utils::otaProfileSupported(profile);
    }

    // Back on the service setting, listening, as soon as a burst is over.
    static void listen() {
        if (!tuned) return;
        tuned = false;
        LoRa_Utils::endTestBurst();
    }

    static const char* refusal() {
        if (isUpdatingOTA || RF_OTA::busy() || RF_OTA::bridgeActive() || RF_ROUTE::busy()) return "TEST REFUSED OTA BUSY";
        if (Config.digi.ecoMode == 1) return "TEST REFUSED ECO MODE";
        if (!Config.loramodule.txActive || pendingTxOff || pendingRestart) return "TEST REFUSED TX OFF";
        return nullptr;
    }

    // The engine changes state without a trace; report its end once.
    static void reportEnd(bool wasBusy) {
        if (!engine.busy()) listen();
        if (wasBusy && !engine.busy())
            Serial.printf("[RFTEST] Ended: %s, %lu frames\n", engine.lastEnd(), (unsigned long)engine.framesSent());
    }

    String process(const String& argument) {
        const auto& radio = Config.loramodule;
        const bool wasBusy = engine.busy();
        if (!wasBusy) {
            const size_t bytes = frameBytes(radio.txSpreadingFactor, radio.txSignalBandwidth, radio.txCodingRate4);
            engine.setAirtimes(
                airtimeMs(radio.txSpreadingFactor, radio.txSignalBandwidth, radio.txCodingRate4, bytes),
                airtimeMs(radio.rxSpreadingFactor, radio.rxSignalBandwidth, radio.rxCodingRate4, kCommandBytes), bytes);
            engine.setRadioCheck(radio.txFreq, supported);
        }
        const String answer = engine.process(argument.c_str(), millis(), refusal()).c_str();
        if (!wasBusy && engine.busy()) {
            const Radio& r = engine.radio();
            Serial.printf("[RFTEST] Accepted: %s, %lu Hz BW %lu SF%u, %u-byte frames\n", answer.c_str(),
                          (unsigned long)(r.custom() ? r.frequencyHz : radio.txFreq),
                          (unsigned long)(r.custom() ? r.bandwidthHz : radio.txSignalBandwidth),
                          unsigned(r.custom() ? r.sf : radio.txSpreadingFactor), unsigned(engine.frameSize()));
        }
        reportEnd(wasBusy);
        return answer;
    }

    bool busy() { return engine.busy(); }

    String status() { return engine.status(millis()).c_str(); }

    void stop(const char* reason) {
        const bool wasBusy = engine.busy();
        engine.stop(reason);
        reportEnd(wasBusy);
    }

    // Signed commands addressed to this station; everything else heard
    // during a test is dropped.
    static void handleControl(const String& packet) {
        const int gt = packet.indexOf('>'), info = packet.indexOf(':');
        if (gt < 1 || info < gt || packet.length() < unsigned(info + 12) ||
            packet[info + 1] != ':' || packet[info + 11] != ':') return;
        const String station = Config.tacticalCallsign == "" ? Config.callsign : Config.tacticalCallsign;
        String target = packet.substring(info + 2, info + 11);
        target.trim();
        if (target != station || !packet.substring(info + 12).startsWith("!RC1:")) return;
        const String sender = packet.substring(0, gt);
        STATION_Utils::updateLastHeard(sender);
        APRS_IS_Utils::processReceivedLoRaMessage(sender, packet.substring(info + 2), false, station);
    }

    void loop() {
        if (!tuned) {
            const String packet = LoRa_Utils::receivePacket();
            if (packet != "") handleControl(packet);
        }
        if (pendingTxOff || pendingRestart || !Config.loramodule.txActive) stop("TX off or restart");
        if (!engine.busy()) return;     // the ordinary loop sends the queued answer

        if (engine.poll(millis(), !STATION_Utils::outputPacketBufferEmpty(), !tuned && LoRa_Utils::isReceiving())) {
            bool ok = true;
            if (!tuned) {
                const Radio& r = engine.radio();
                tuned = true;
                ok = LoRa_Utils::beginTestBurst(r.frequencyHz, r.bandwidthHz, r.sf, kCustomCodingRate);
            }
            const std::string data = frame(Config.callsign.c_str(), Config.tacticalCallsign.c_str(), engine.frameNumber(), engine.frameSize());
            engine.sent(ok && LoRa_Utils::sendTestFrame(reinterpret_cast<const uint8_t*>(data.data()), data.size()));
        }
        if (!engine.transmitting()) listen();
        reportEnd(true);
        // Answers leave during the silences only, after poll() has seen them.
        if (!engine.transmitting()) STATION_Utils::processOutputPacketBuffer();
    }
}
