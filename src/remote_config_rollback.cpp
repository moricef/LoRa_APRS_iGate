#include <Arduino.h>
#include <SPIFFS.h>
#include "remote_config.h"

// Rollback of a remote radio link change. Two files in SPIFFS:
//   /igate_conf.prev.json  the configuration in use before the change
//   /cfg_confirm           present while the new link waits for CFG=CONFIRM
namespace REMOTE_CONFIG {

    namespace {
        const char* kConfig   = "/igate_conf.json";
        const char* kPrevious = "/igate_conf.prev.json";
        const char* kPending  = "/cfg_confirm";
        bool          waiting = false;
        unsigned long started = 0;

        bool copyFile(const char* from, const char* to) {
            File in = SPIFFS.open(from, "r");
            if (!in) return false;
            File out = SPIFFS.open(to, "w");
            if (!out) { in.close(); return false; }
            uint8_t buffer[256];
            size_t n;
            bool ok = true;
            while ((n = in.read(buffer, sizeof buffer)) > 0)
                if (out.write(buffer, n) != n) { ok = false; break; }
            in.close();
            out.close();
            return ok;
        }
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
        if (!linkStaged()) return true;
        // A rollback target already exists (change committed but not yet
        // restarted, or not yet confirmed): keep the last confirmed file.
        if (linkConfirmationPending()) return true;
        if (!copyFile(kConfig, kPrevious)) {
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
        return true;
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
        waiting = false;
        Serial.println("Remote radio change not confirmed: previous configuration restored");
        if (copyFile(kPrevious, kConfig)) {
            SPIFFS.remove(kPending);
            SPIFFS.remove(kPrevious);
            delay(200);
            ESP.restart();
        }
    }

}
