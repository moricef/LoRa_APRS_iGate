#ifdef ENABLE_RF_OTA
#include "remote_signing_key.h"
#include "ota_signing.h"

namespace REMOTE_SIGNING_KEY {

    namespace {
        constexpr unsigned long kPartTimeoutMs = 10UL * 60UL * 1000UL;
        unsigned      pendingSlot = 0;
        long          pendingId   = 0;
        String        pendingPart;
        unsigned long pendingAt   = 0;
        // Last key saved, to answer a repeated part B.
        unsigned      savedSlot   = 0;
        long          savedId     = 0;
        String        savedPart, savedFingerprint;

        String slotText(unsigned slot) {
            if (OTA_SIGNING::slotState(slot) == OTA_SIGNING::Slot::Unreadable) return String(slot + 1) + "=ERR";
            const String print = OTA_SIGNING::fingerprint(slot);
            if (print == "") return String(slot + 1) + "=-";
            return String(slot + 1) + "=" + String(OTA_SIGNING::keyId(slot)) + " " + print;
        }
    }

    String policyText() {
        switch (OTA_SIGNING::policy()) {
            case OTA_SIGNING::Policy::Required: return "REQUIRED";
            case OTA_SIGNING::Policy::Optional: return "OPTIONAL";
            default:                            return "UNREADABLE";
        }
    }

    bool anyKey() { return OTA_SIGNING::fingerprint(0) != "" || OTA_SIGNING::fingerprint(1) != ""; }

    String process(const String& argument) {
        if (argument == "?") return "KEY " + slotText(0) + " " + slotText(1) + " " + policyText();

        // REQUIRED,1 makes signed images mandatory, REQUIRED,0 optional.
        if (argument == "REQUIRED,1" || argument == "REQUIRED,0") {
            const bool required = argument[9] == '1';
            if (required && !anyKey()) return "KEY NO KEY INSTALLED";
            if (!OTA_SIGNING::setRequired(required)) return "KEY ERROR policy not saved";
            return "KEY " + policyText();
        }

        // <slot>,CLEAR removes a key, except the last one while signed
        // images are required.
        if ((argument == "1,CLEAR" || argument == "2,CLEAR")) {
            const unsigned slot = unsigned(argument[0] - '1');
            if (OTA_SIGNING::policy() != OTA_SIGNING::Policy::Optional &&
                OTA_SIGNING::fingerprint(1 - slot) == "")
                return "KEY LAST KEY, SET REQUIRED,0 FIRST";
            if (!OTA_SIGNING::clearKey(slot)) return "KEY ERROR not cleared";
            return "KEY " + slotText(0) + " " + slotText(1);
        }

        // <slot>,<id>,<A|B>,<part>
        const int c1 = argument.indexOf(',');
        const int c2 = c1 < 0 ? -1 : argument.indexOf(',', c1 + 1);
        const int c3 = c2 < 0 ? -1 : argument.indexOf(',', c2 + 1);
        if (c3 < 0) return "KEY SYNTAX";
        const String slotArg  = argument.substring(0, c1);
        const long   id       = argument.substring(c1 + 1, c2).toInt();
        const String which    = argument.substring(c2 + 1, c3);
        const String part     = argument.substring(c3 + 1);
        if (slotArg != "1" && slotArg != "2") return "KEY SLOT";
        if (id < 1 || id > 255) return "KEY ID";
        const unsigned slot = unsigned(slotArg[0] - '1');

        if (which == "A") {
            if (part.length() != 22) return "KEY PART LENGTH";
            pendingSlot = slot;
            pendingId   = id;
            pendingPart = part;
            pendingAt   = millis();
            return "KEY " + slotArg + " PART A OK";
        }
        if (which != "B") return "KEY SYNTAX";
        if (part.length() != 21) return "KEY PART LENGTH";
        if (pendingPart == "" || pendingSlot != slot || pendingId != id ||
            millis() - pendingAt > kPartTimeoutMs) {
            pendingPart = "";
            // Part B again: its key was saved, only the answer was lost.
            if (part == savedPart && slot == savedSlot && id == savedId && OTA_SIGNING::fingerprint(slot) == savedFingerprint)
                return "KEY SAVED " + slotArg + " " + String(id) + " " + savedFingerprint;
            return "KEY SEND PART A FIRST";
        }
        const String publicKey = pendingPart + part;
        pendingPart = "";
        const char* error = OTA_SIGNING::setKey(slot, uint8_t(id), publicKey);
        if (error) return "KEY ERROR " + String(error).substring(0, 40);
        savedPart        = part;
        savedSlot        = slot;
        savedId          = id;
        savedFingerprint = OTA_SIGNING::fingerprint(slot);
        return "KEY SAVED " + slotArg + " " + String(id) + " " + savedFingerprint;
    }

}
#endif
