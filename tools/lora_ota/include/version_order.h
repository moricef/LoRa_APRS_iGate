#pragma once
#include <cstddef>
#include <cstdint>
namespace labota {
// True when a version is certainly older than another one of the same series:
// 4.0.2RXT-OTA2.9 is older than 4.0.2RXT-OTA2.13. Digit runs compare as
// numbers. Different text (another series) is never called older, and a final
// "-P2" names the partition table, not a version. Same rule in Graywolf
// (pkg/radioota/version_order.go), same test vectors.
inline size_t versionLength(const char* v,size_t max) {
    size_t n=0;
    while(n<max && v[n])++n;
    size_t d=n;
    while(d && v[d-1]>='0' && v[d-1]<='9')--d;
    return d<n && d>=2 && v[d-1]=='P' && v[d-2]=='-'?d-2:n;
}
inline bool olderVersion(const char* candidate,size_t candidateMax,const char* running,size_t runningMax) {
    const size_t a=versionLength(candidate,candidateMax),b=versionLength(running,runningMax);
    auto digit=[](char c) {return c>='0' && c<='9';};
    size_t i=0,j=0;
    while(i<a && j<b) {
        if(digit(candidate[i]) && digit(running[j])) {
            uint64_t x=0,y=0;
            for(;i<a && digit(candidate[i]);++i)x=x>UINT32_MAX?x:x*10+uint64_t(candidate[i]-'0');
            for(;j<b && digit(running[j]);++j)y=y>UINT32_MAX?y:y*10+uint64_t(running[j]-'0');
            if(x!=y)return x<y;
        } else if(candidate[i]!=running[j])return false;
        else {++i;++j;}
    }
    return false;
}
}
