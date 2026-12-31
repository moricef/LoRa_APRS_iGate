#pragma once
#include <cstdint>
#include <cstddef>
#include <functional>
#include <vector>
struct Sent {std::vector<uint8_t> frame;bool fast;};
struct Station {
    std::vector<Sent> sent;std::vector<std::vector<uint8_t>> orders;bool fast=false;
    std::function<void(const uint8_t*,size_t)> receive,send;
    std::function<void()> tick,keep,end;
    std::function<bool()> busy,behind;
    std::function<void(bool)> upstream;
    std::function<bool(const uint8_t*,const uint8_t*)> serves;
    std::function<const char*(const char*,const char*,const char*,const char*)> relay;
    std::function<const char*(const char*,const char*)> target;
    std::function<const char*(bool)> off; // argument: the settings cannot be erased
    std::function<void(char*,size_t)> describe;
};
Station* station_R1();Station* station_R2();Station* station_T();
