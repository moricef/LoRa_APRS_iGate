#pragma once
// Operator signing keys for LoRa OTA manifests, and the station's policy.
// Both live in their own NVS namespace and are changed locally (USB console
// or WebUI), or over LoRa by a signed KEY= command (remote_signing_key.cpp).
#ifdef ENABLE_RF_OTA
#include <Arduino.h>
#include "signed_manifest.h"

namespace OTA_SIGNING {
enum class Policy { Optional, Required, Unreadable };
// Unreadable (NVS error) blocks every radio installation, like Required
// with no usable key.
Policy policy();
bool setRequired(bool required);
// Fills the keyring; false on an NVS read error (no key is then trusted).
bool loadKeyring(labota::Keyring& keys);
// slot 0 or 1, key id 1-255 unique among slots, 32-byte public key as 43
// Base64URL characters without padding. Returns nullptr or an error text.
const char* setKey(unsigned slot, uint8_t id, const String& publicKey);
bool clearKey(unsigned slot);
// One slot read on its own, for display and repair. An unreadable slot
// still blocks radio installation (loadKeyring fails); writing a key over
// it repairs it.
enum class Slot { Empty, Installed, Unreadable };
Slot slotState(unsigned slot);
// For display: "" when the slot is empty or unreadable.
String fingerprint(unsigned slot);
uint8_t keyId(unsigned slot);
#ifdef RFOTA_DIAGNOSTICS
// Bench only: make the policy (required=2) or key slot 1 (a 5-byte record)
// unreadable, to check that radio installation is then blocked.
bool corruptForTest(bool policy);
#endif
}
#endif
