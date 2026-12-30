#include "version_order.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
int main() {
    std::ifstream in("testdata/version_order.txt");std::string a,b,want;int n=0;
    while(in>>a>>b>>want) {
        if(labota::olderVersion(a.c_str(),40,b.c_str(),40)!=(want=="older")) {
            std::printf("%s / %s\n",a.c_str(),b.c_str());return 1;
        }
        ++n;
    }
    assert(n==11);
    char field[24];memcpy(field,"4.0.2RXT-OTA2.9xxxxxxxxx",24); // no terminator in a full field
    assert(labota::olderVersion(field,24,"4.0.2RXT-OTA2.13",40));
}
