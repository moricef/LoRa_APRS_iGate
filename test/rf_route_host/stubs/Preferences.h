#pragma once
#include <Arduino.h>
#include <map>
#include <vector>
// In-memory settings; the build renames the class so each station has its own.
class Preferences {
    inline static std::map<std::string,std::string> values;std::string prefix;
public:
    bool begin(const char* n,bool=false) {prefix=std::string(n)+'/';return true;}
    void end() {}
    inline static bool clearFails=false;
    bool remove(const char* k) {return values.erase(prefix+k)!=0;}
    bool clear() {if(clearFails)return false;for(auto i=values.begin();i!=values.end();)i=i->first.rfind(prefix,0)==0?values.erase(i):std::next(i);return true;}
    bool isKey(const char* k) {return values.count(prefix+k);}
    String getString(const char* k,const String& d) {return isKey(k)?String(values[prefix+k]):d;}
    size_t putString(const char* k,const char* v) {values[prefix+k]=v;return strlen(v);}
    uint8_t getUChar(const char* k,uint8_t d) {return isKey(k)?uint8_t(values[prefix+k][0]):d;}
    size_t putUChar(const char* k,uint8_t v) {values[prefix+k]=std::string(1,char(v));return 1;}
    size_t getBytesLength(const char* k) {return isKey(k)?values[prefix+k].size():0;}
    size_t getBytes(const char* k,void* o,size_t n) {size_t l=getBytesLength(k);if(l>n)return 0;memcpy(o,values[prefix+k].data(),l);return l;}
    size_t putBytes(const char* k,const void* d,size_t n) {values[prefix+k]=std::string(static_cast<const char*>(d),n);return n;}
};
