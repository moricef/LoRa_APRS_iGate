#pragma once
#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
struct String : std::string {
    using std::string::string;
    String(const std::string& s):std::string(s) {}
    String(const char* s=""):std::string(s) {}
    bool isEmpty() const {return empty();}
};
extern uint32_t hostMillis;
inline uint32_t millis() {return hostMillis;}
struct HostSerial {void printf(const char*,...) {} void println(const char*) {}};
inline HostSerial Serial;
struct HostEsp {void restart() {}};
inline HostEsp ESP;
