#ifndef LACF_TEST_H_
#define LACF_TEST_H_

#include <Arduino.h>

// Evidence log for the LACF RF trials. Build with -DLACF_RF_TEST to read it at
// GET /lacf/log and to inject frames at POST /lacf/tx (web admin login applies).
namespace LACF_Test {

    void trace(const String& line);             // also printed on the serial port

#ifdef LACF_RF_TEST
    void setupRoutes(void* server);             // AsyncWebServer*
    void loop();                                // sends a pending injected frame
#endif
}

#endif
