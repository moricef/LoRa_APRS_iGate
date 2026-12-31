#pragma once
#include <Arduino.h>
#include <map>
class Preferences {
    inline static std::map<std::string, std::string> values;
    std::string prefix;
public:
    bool begin(const char* n, bool = false) { prefix = std::string(n) + '/'; return true; }
    void end() {}
    bool remove(const char* k) { return values.erase(prefix + k) != 0; }
    size_t getBytesLength(const char* k) { return values.count(prefix + k) ? values[prefix + k].size() : 0; }
    size_t getBytes(const char* k, void* out, size_t n) {
        const size_t have = getBytesLength(k);
        if (have > n) return 0;
        memcpy(out, values[prefix + k].data(), have);
        return have;
    }
    size_t putBytes(const char* k, const void* in, size_t n) { values[prefix + k].assign(static_cast<const char*>(in), n); return n; }
    uint64_t getULong64(const char*, uint64_t d) { return d; }
    size_t putULong64(const char*, uint64_t) { return 8; }
};
