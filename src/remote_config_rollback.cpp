#include <Arduino.h>
#include <SPIFFS.h>
#include "config_file_store.h"
#include "remote_config.h"

// Rollback of a remote radio link change. Two files in SPIFFS:
//   /igate_conf.prev.json  the configuration in use before the change
//   /cfg_confirm           present while the new link waits for CFG=CONFIRM
namespace REMOTE_CONFIG {

    namespace {
        const char* kPrevious = "/igate_conf.prev.json";
        const char* kPending  = "/cfg_confirm";
        bool          waiting = false;
        unsigned long started = 0;

        bool          keptNow = false;    // rollback files created by the COMMIT in progress
    }

    void setupRollback() {
        captureBootLink();
        if (SPIFFS.exists(kPending) && SPIFFS.exists(kPrevious)) {
            waiting = true;
            started = millis();
            Serial.printf("Remote radio change: waiting %lu min for CFG=CONFIRM\n", kConfirmMinutes);
        } else if (SPIFFS.exists(kPending)) {
            SPIFFS.remove(kPending);
        }
    }

    bool linkConfirmationPending() { return waiting || SPIFFS.exists(kPending); }

    bool beforeCommit() {
        keptNow = false;
        if (!linkStaged()) return true;
        // A rollback target already exists (change committed but not yet
        // restarted, or not yet confirmed): keep the last confirmed file.
        if (linkConfirmationPending()) return true;
        if (!CONFIG_FILE::keepCopy(SPIFFS, kPrevious)) {
            Serial.println("Remote radio change: previous configuration not kept, not saved");
            return false;
        }
        File flag = SPIFFS.open(kPending, "w");
        if (!flag) {
            SPIFFS.remove(kPrevious);
            return false;
        }
        flag.print("1");
        flag.close();
        keptNow = true;
        return true;
    }

    void commitFailed() {
        if (!keptNow) return;
        keptNow = false;
        SPIFFS.remove(kPending);
        SPIFFS.remove(kPrevious);
    }

    std::string confirm() {
        if (!waiting && !SPIFFS.exists(kPending)) return "CFG NOTHING TO CONFIRM";
        if (!waiting) return "CFG RESTART FIRST";
        waiting = false;
        SPIFFS.remove(kPending);
        SPIFFS.remove(kPrevious);
        return "CFG CONFIRMED";
    }

    void loopRollback() {
        if (waiting && millis() - started >= kConfirmMinutes * 60000UL) restorePrevious();
    }

    void restorePrevious() {
        if (!waiting) return;
        if (!CONFIG_FILE::restore(SPIFFS, kPrevious)) {
            Serial.println("Remote radio change not confirmed: previous configuration not restored, trying again in 1 min");
            started = millis() - (kConfirmMinutes - 1) * 60000UL;
            return;
        }
        waiting = false;
        Serial.println("Remote radio change not confirmed: previous configuration restored");
        SPIFFS.remove(kPending);
        SPIFFS.remove(kPrevious);
        delay(200);
        ESP.restart();
    }

}
