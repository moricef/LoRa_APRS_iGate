#pragma once
#include <Arduino.h>
#include <vector>
struct LoraModule { bool txActive = true, rxActive = true; };
struct Configuration {
    String callsign = "PINAL";
    LoraModule loramodule;
    bool rxtEnabled = false;
    int rememberStationTime = 30;
    struct { double latitude = 0, longitude = 0; } beacon;
    struct { int mode = 2, ecoMode = 0; } digi;
    struct { bool active = false; } aprs_is;
    struct { bool alwaysOn = true; int timeout = 10; } display;
    struct { bool rfOnly = true; String authController = "CTRL-1"; } remoteManagement;
    bool writeFile();
};
