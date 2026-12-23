#ifndef REMOTE_SIGNING_KEY_H_
#define REMOTE_SIGNING_KEY_H_

#include <Arduino.h>

// Installing an operator signing key through an authenticated command
// received over LoRa. The 43-character public key does not fit one message:
//   KEY=<slot>,<id>,A,<characters 1-22>
//   KEY=<slot>,<id>,B,<characters 23-43>
//   KEY=?             installed keys and signature policy
//   KEY=<slot>,CLEAR  remove a key (not the last one while required)
//   KEY=REQUIRED,1|0  make signed images mandatory or optional
// A key sent to an occupied slot replaces it. Everything is done over LoRa
// with the remote command key (RCSK), so that a remote site never needs a
// visit.
namespace REMOTE_SIGNING_KEY {
    String process(const String& argument);   // text after "KEY=", case preserved
}

#endif
