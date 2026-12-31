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

#include "configuration.h"
#include "battery_utils.h"
#include "station_utils.h"
#include "query_utils.h"
#include "lora_utils.h"
#include "remote_auth.h"
#include "remote_config.h"
#include "rf_test.h"
#ifdef ENABLE_RF_OTA
#include "remote_signing_key.h"
#endif
#include "firmware_build.h"
#include "recent_answers.h"


extern Configuration                    Config;
extern std::vector<LastHeardStation>    lastHeardStations;
extern int                              rssi;
extern float                            snr;
extern int                              freqOffset;
extern bool                             shouldSleepLowVoltage;
extern bool                             saveNewDigiEcoModeConfig;
extern bool                             pendingTxOff;
extern bool                             pendingRestart;
extern String                           versionNumber;


namespace QUERY_Utils {

    static RecentAnswers recentAnswers;

    String process(const String& query, const String& station, bool queryFromAPRSIS, bool thirdParty,
                   const String& responder) {
        String answer;
        String effectiveQuery = query;
        bool authenticatedCommand = false;
        uint64_t acceptedCounter = 0;
        const bool authenticationEnabled = REMOTE_AUTH::configured();

        if (query.startsWith("!RC1:")) {
            if (queryFromAPRSIS && Config.remoteManagement.rfOnly) return "";
            const REMOTE_AUTH::Result authentication = REMOTE_AUTH::verifyAndConsume(
                query, station, Config.remoteManagement.authController, Config.callsign);
            if (authentication.status == REMOTE_AUTH::Status::Replay) {
                // The same APRS message can arrive through several RF paths or
                // be retried until its APRS ACK is received. It has already
                // been authenticated and executed, so do not turn that normal
                // duplicate into a misleading authentication failure.
                Serial.printf("Authenticated remote command duplicate ignored at counter %llu\n",
                              static_cast<unsigned long long>(authentication.counter));
                // Older than the replay window: not a retry of a recent
                // command but a controller that lost its counter. The
                // command was not executed; tell the controller where to
                // resume, naming the refused counter.
                if (authentication.counter + 64 <= REMOTE_AUTH::acceptedCounter())
                    answer = REMOTE_AUTH::counterAnswer(station, Config.callsign,
                                                        REMOTE_AUTH::base36(authentication.counter));
                // Repeated because its answer did not arrive: send that again.
                if (answer == "") answer = recentAnswers.repeat(authentication.counter, millis()).c_str();
                if (answer == "") return "";
            } else if (authentication.status != REMOTE_AUTH::Status::Accepted) {
                if (station == Config.remoteManagement.authController) {
                    Serial.printf("Remote command authentication rejected: %s\n",
                                  REMOTE_AUTH::statusText(authentication.status));
                    answer = "AUTH FAILED";
                }
            } else {
                effectiveQuery = "?" + authentication.command;
                authenticatedCommand = true;
                acceptedCounter = authentication.counter;
                Serial.printf("Authenticated remote command accepted at counter %llu\n",
                              static_cast<unsigned long long>(authentication.counter));
            }
        }

        String queryQuestion = effectiveQuery;
        queryQuestion.toUpperCase();
        const bool stateChangingCommand = queryQuestion.startsWith("?EM=OFF") ||
                                          queryQuestion.startsWith("?EM=ON") ||
                                          queryQuestion.startsWith("?TX=ON") ||
                                          queryQuestion.startsWith("?TX=OFF") ||
                                          queryQuestion.startsWith("?COMMIT") ||
                                          queryQuestion.startsWith("?RESTART");
        if (answer != "") {
            // Authentication failure response already selected above.
        } else if (queryQuestion.startsWith("?TEST=")) {
            // Transmission test: signed, over LoRa only.
            if (!authenticatedCommand || queryFromAPRSIS) {
                if (station == Config.remoteManagement.authController || STATION_Utils::isManager(station))
                    answer = "AUTH REQUIRED";
            } else {
                answer = RF_TEST::process(effectiveQuery.substring(6));
            }
        } else if (authenticatedCommand && RF_TEST::busy() &&
                   !queryQuestion.startsWith("?TX=") && queryQuestion != "?RESTART") {
            answer = RF_TEST::status();         // not executed: send it again after the test
        } else if (queryQuestion == "?RXT=ON" || queryQuestion == "?RXT=OFF" || queryQuestion == "?RXT=?") {
            // RXT control has no unsigned legacy form, even without a key.
            if (!authenticatedCommand) {
                if (station == Config.remoteManagement.authController || STATION_Utils::isManager(station))
                    answer = "AUTH REQUIRED";
            } else {
                if (queryQuestion == "?RXT=ON") Config.rxtEnabled = true;
                else if (queryQuestion == "?RXT=OFF") Config.rxtEnabled = false;
                answer = Config.rxtEnabled ? "RXT=ON" : "RXT=OFF";
            }
        } else if (queryQuestion.startsWith("?KEY=")) {
            // Operator signing key: signed, over LoRa only, empty slot only.
            if (!authenticatedCommand || queryFromAPRSIS) {
                if (station == Config.remoteManagement.authController || STATION_Utils::isManager(station))
                    answer = "AUTH REQUIRED";
            } else {
#ifdef ENABLE_RF_OTA
                answer = REMOTE_SIGNING_KEY::process(effectiveQuery.substring(5));
#else
                answer = "KEY UNSUPPORTED";
#endif
            }
        } else if (queryQuestion.startsWith("?CFG=")) {
            // Configuration changes are signed and travel over LoRa only.
            if (!authenticatedCommand || queryFromAPRSIS) {
                if (station == Config.remoteManagement.authController || STATION_Utils::isManager(station))
                    answer = "AUTH REQUIRED";
            } else {
                // The value keeps its case: read it from the query as received.
                if (queryQuestion == "?CFG=CONFIRM") answer = REMOTE_CONFIG::confirm().c_str();
                else answer = REMOTE_CONFIG::process(effectiveQuery.substring(5).c_str()).c_str();
            }
        } else if (queryQuestion.startsWith("?RCC ")) {
            // Only the authorised controller can use the answer.
            if (authenticationEnabled && station == Config.remoteManagement.authController &&
                !(queryFromAPRSIS && Config.remoteManagement.rfOnly))
                answer = REMOTE_AUTH::counterAnswer(station, Config.callsign, queryQuestion.substring(5));
        } else if (queryQuestion == "?APRS?" || queryQuestion == "H" || queryQuestion == "HELP" || queryQuestion=="?") {
            answer.concat("?APRSV ?APRSP ?APRSL ?APRSSR ?EM=? ?TX=? "); // ?APRSH ?WHERE callsign
        } else if (queryQuestion == "?APRSV") {
            answer.concat("CA2RXU_LoRa_iGate v");
            answer.concat(versionNumber);
            answer.concat(" ");
            answer.concat(FIRMWARE_BUILD_UTC);
        } else if (queryQuestion == "?APRSP") {
            answer.concat("iGate QTH: ");
            answer.concat(String(Config.beacon.latitude,2));
            answer.concat(" ");
            answer.concat(String(Config.beacon.longitude,2));
        } else if (queryQuestion == "?APRSL") {
            if (lastHeardStations.size() == 0) {
                char answerArray[50];
                snprintf(answerArray, sizeof(answerArray), "No Station Listened in the last %d min.", Config.rememberStationTime);
                answer.concat(answerArray);
            } else {
                for (int i=0; i<lastHeardStations.size(); i++) {
                    answer += lastHeardStations[i].station + " ";
                }
                answer.trim();
            }
        } else if (queryQuestion == "?APRSSR") {
            char signalData[35];
            snprintf(signalData, sizeof(signalData), " %ddBm / %.2fdB / %dHz", rssi, snr, freqOffset);
            answer.concat(signalData);
        } /*else if (queryQuestion.indexOf("?APRSH") == 0) {
            // sacar callsign despues de ?APRSH
            Serial.println("escuchaste a X estacion? en las ultimas 24 o 8 horas?");
            answer.concat("?APRSH on development 73!");
        } *//*else if (queryQuestion.indexOf("?WHERE") == 0) {
            // agregar callsign para completar donde esta X callsign --> posicion
            Serial.println("estaciones escuchadas directo (ultimos 30 min)");
            answer.concat("?WHERE on development 73!");
        } */
        else if (authenticationEnabled && stateChangingCommand && !authenticatedCommand) {
            if (STATION_Utils::isManager(station)) answer = "AUTH REQUIRED";
        }
        else if ((authenticatedCommand || STATION_Utils::isManager(station)) &&
                 (!queryFromAPRSIS || !Config.remoteManagement.rfOnly)) {
            int digiMode            = Config.digi.mode;
            int digiEcoMode         = Config.digi.ecoMode;
            int radioTxActive       = Config.loramodule.txActive;
            bool onlyRadioActive    = radioTxActive && Config.loramodule.rxActive && !Config.aprs_is.active;
            if (queryQuestion == "?EM=OFF") {
                if ((digiMode == 1 || digiMode == 2 || digiMode == 3) && onlyRadioActive) {
                    if (digiEcoMode == 1 || digiEcoMode == 2) { // Exit Digipeater EcoMode or Digipeater without WiFiAP
                        answer = (digiEcoMode == 1) ? "DigiEcoMode:OFF" : "Digipeater + WiFiAP enabled";
                        Config.digi.ecoMode         = 0;
                        Config.display.alwaysOn     = true;
                        Config.display.timeout      = 10;
                        shouldSleepLowVoltage       = true;     // to make sure all packets in outputPacketBuffer are sent before restart.
                        saveNewDigiEcoModeConfig    = true;
                    } else {
                        answer = "DigiEcoMode was OFF";
                    }
                } else {
                    answer = "Digipeater Mode control not possible";
                }
            } else if (queryQuestion == "?EM=ON") {
                if ((digiMode == 1 || digiMode == 2 || digiMode == 3) && onlyRadioActive) {
                    if (digiEcoMode == 0) {     // Start Digipeater EcoMode
                        answer = "DigiEcoMode:ON";
                        Config.digi.ecoMode         = 1;
                        shouldSleepLowVoltage       = true;     // to make sure all packets in outputPacketBuffer are sent before restart.
                        saveNewDigiEcoModeConfig    = true;
                    } else {
                        answer = "DigiEcoMode was ON";
                    }
                } else {
                    answer = "Digipeater Mode control not possible";
                }
            } else if (queryQuestion == "?EM=?") {    // Digipeater EcoMode Status
                switch (digiEcoMode) {
                    case 0:  answer = "DigiEcoMode:OFF"; break;
                    case 1:  answer = "DigiEcoMode:ON"; break;
                    default: answer = "DigiEcoMode:OFF/Only Serial Output";
                }
            } else  if (queryQuestion == "?TX=ON") {
                if (radioTxActive) {
                    answer = "TX was ON";
                } else {
                    Config.loramodule.txActive = true;
                    answer = "TX=ON";
                }
                pendingTxOff = false;       // also cancels a ?TX=OFF whose answer is still queued
            } else if (queryQuestion == "?TX=OFF") {
                if (!radioTxActive || pendingTxOff) {
                    answer = "TX was OFF";
                } else {
                    pendingTxOff = true;    // TX is cut once the ack and this answer are sent
                    answer = "TX=OFF";
                }
            } else if (queryQuestion == "?TX=?") {
                answer = (radioTxActive && !pendingTxOff) ? "TX=ON" : "TX=OFF";
            } else if (queryQuestion == "?RESTART") {    // after the ack and this answer are sent
                pendingRestart = true;
                answer = "Restarting";
            } else if (queryQuestion == "?COMMIT") {     // saving for next reboot
                if (!REMOTE_CONFIG::beforeCommit()) {
                    answer = "CFG BACKUP FAILED, NOT SAVED";
                } else {
                    answer = REMOTE_CONFIG::linkStaged() ? "New Config Saved, radio link after RESTART" : "New Config Saved";
                    LoraModule running;
                    REMOTE_CONFIG::applyStagedLink(running);        // the file gets the staged link
                    if (pendingTxOff) Config.loramodule.txActive = false;   // save TX as it will be once the answer is sent
                    if (!Config.writeFile()) {
                        REMOTE_CONFIG::commitFailed();
                        answer = "WRITE FAILED, NOT SAVED";
                    }
                    if (pendingTxOff) Config.loramodule.txActive = true;
                    REMOTE_CONFIG::restoreRunningLink(running);     // keep the boot link until the restart
                }
            }
        }

        if (answer == "") return "";
        if (authenticatedCommand) recentAnswers.remember(acceptedCounter, answer.c_str(), millis());

        String queryAnswer;
        if (queryFromAPRSIS) {
            queryAnswer = responder + ">APLRG1,TCPIP,qAC";
        } else {
            queryAnswer = STATION_Utils::localReplyHeader(responder, station, thirdParty);
        }
        queryAnswer += "::";

        String processedStation = station;
        for (int i = station.length(); i < 9; i++) {
            processedStation += ' ';
        }
        queryAnswer += processedStation;
        queryAnswer += ":";
        queryAnswer += answer;

        queryAnswer += " *";
        queryAnswer += char(random(97, 123));
        queryAnswer += char(random(97, 123));
        queryAnswer += "*";
        return queryAnswer;
    }

}
