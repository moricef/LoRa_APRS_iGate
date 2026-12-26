#ifndef RF_TEST_H_
#define RF_TEST_H_

#include <Arduino.h>

// Signed transmission test (TEST=BURST/STOP/?), see rf_test_engine.h.
namespace RF_TEST {

    // argument: the text after "TEST=".
    String process(const String& argument);

    bool busy();

    // Replaces the ordinary service in the main loop while busy(): the
    // station only transmits test frames and answers signed commands.
    void loop();

    void stop(const char* reason);
    String status();
}

#endif
