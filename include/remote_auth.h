/* Copyright (C) 2026 Ricardo Guzman - CA2RXU
 *
 * This file is part of LoRa APRS iGate.
 *
 * LoRa APRS iGate is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef REMOTE_AUTH_H_
#define REMOTE_AUTH_H_

#include <Arduino.h>

namespace REMOTE_AUTH {

    enum class Status {
        NotEnvelope,
        Disabled,
        Malformed,
        WrongController,
        Replay,
        BadTag,
        StorageError,
        Accepted,
    };

    struct Result {
        Status status = Status::NotEnvelope;
        String command;
        uint64_t counter = 0;
    };

    bool configured();
    // First 3 bytes of SHA-256 over the 32 key bytes, as 6 lowercase hex digits.
    // Lets an operator compare the key installed here with Graywolf's
    // without showing it. Empty when no key is installed.
    String keyFingerprint(const uint8_t key[32]);
    String fingerprint();
    uint64_t acceptedCounter();
    // "RCC <highest accepted counter> <nonce> <tag>" for the authorised
    // controller, so that it can resume above this station's counter after
    // losing its own. The nonce is the one of a ?RCC query, or the counter of
    // a refused stale command (both base 36, 1..13 characters); the tag binds
    // controller, station, nonce and counter under the command key (domain
    // LORA-APRS-RCC). Empty when no key is installed or the nonce is invalid.
    String counterAnswer(const String& controller, const String& target, const String& nonce);
    String base36(uint64_t value);
    bool setSecret(const String& base64UrlSecret);
    bool clearSecret();
    // Domain-separated authentication for the experimental binary OTA protocol.
    // The key itself never leaves this module.
    bool otaTag(const uint8_t* frame,size_t size,uint8_t digest[32]);
    Result verifyAndConsume(const String& envelope, const String& controller,
                            const String& expectedController, const String& target);
    const char* statusText(Status status);

}

#endif
