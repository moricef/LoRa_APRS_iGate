#pragma once
// String of the digipeater test, with a clock and what query_utils.cpp needs.
#define millis stubMillis
#include "../../digi-host/stubs/Arduino.h"
#undef millis
#include <cstring>
extern uint32_t hostMillis;
inline unsigned long millis() { return hostMillis; }
inline long random(long low, long) { return low; }
struct HostSerial { template <class... T> void printf(T...) {} void println(const char*) {} };
inline HostSerial Serial;
