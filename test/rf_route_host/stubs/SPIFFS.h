#pragma once
struct HostFiles {bool begin(bool) {return true;} bool exists(const char*) {return false;} bool rename(const char*,const char*) {return true;}};
inline HostFiles SPIFFS;
