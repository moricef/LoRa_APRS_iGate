#pragma once
#include <Arduino.h>
namespace RF_TEST {
    String process(const String&);
    inline bool busy() { return false; }
    inline String status() { return ""; }
}
