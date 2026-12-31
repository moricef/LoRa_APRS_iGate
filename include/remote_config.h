#ifndef REMOTE_CONFIG_H_
#define REMOTE_CONFIG_H_

#include <cstdint>
#include <string>

class LoraModule;

// Reading and changing the WebUI settings through an authenticated remote
// command received over LoRa.
//
//   CFG=<name>,?          read a setting (strings: first part, see below)
//   CFG=<name>,?<offset>  read a long string from <offset>
//   CFG=<name>,<value>    change it in memory
//   CFG=<name>+,<part>    append <part> to a string setting (long values)
//   CFG=CONFIRM           keep a radio link change after the restart
//
// <name> is the WebUI field name (lora.txFormat, beacon.comment...), case
// ignored. String values keep their case. COMMIT saves, RESTART applies the
// settings that are only read at boot. Secrets, credentials, the callsign
// and the remote management settings are not reachable.
namespace REMOTE_CONFIG {

    // argument: the text after "CFG=", as received (case preserved).
    std::string process(const std::string& argument);

    // Radio link settings (frequencies, spreading factors, bandwidths,
    // coding rates, power): a change cuts the link if it is
    // wrong. It is staged, not applied: COMMIT writes it to the file, with
    // an automatic rollback, and it takes effect at the restart.
    void captureBootLink();
    bool linkChanged();                 // staged link differs from the boot link
    bool linkStaged();
    void applyStagedLink(LoraModule& running);        // before Config.writeFile()
    void restoreRunningLink(const LoraModule& running); // after Config.writeFile()

    // FNV-1a 32 bits of a string, used in answers to let the controller
    // check a long value without reading it back.
    uint32_t fingerprint(const std::string& text);

    // Firmware only (SPIFFS): rollback of a radio link change. A COMMIT that
    // changes the link keeps the previous file; after the restart, the new
    // link must be confirmed with CFG=CONFIRM within kConfirmMinutes or the
    // previous file comes back and the station restarts.
    constexpr unsigned long kConfirmMinutes = 10;
    void setupRollback();               // at boot, after Config.setup()
    bool linkConfirmationPending();
    bool beforeCommit();                // false: previous file not kept, do not save
    void commitFailed();                // the file was not written: forget what beforeCommit() kept
    std::string confirm();              // CFG=CONFIRM
    void loopRollback();
    void restorePrevious();             // unconfirmed change: previous file back and restart

}

#endif
