#include "confirm_window.h"
#include <cassert>
#include <cstdio>
int main() {
    using labota::ConfirmWindow;
    ConfirmWindow w;
    w.begin(1000);
    assert(!w.expired(181000) && w.expired(181001)); // nobody heard: as before
    w.heard(11000);
    assert(w.expired(181001));                       // an early order adds nothing
    w.begin(0);w.heard(170000);
    assert(!w.expired(290000) && w.expired(290001));
    for(uint32_t t=170000;t<900000;t+=30000)w.heard(t);
    assert(!w.expired(480000) && w.expired(480001)); // no traffic extends the limit
    w.begin(UINT32_MAX-9999);w.heard(160000);        // millis wrap
    assert(!w.expired(280000) && w.expired(280001));
    puts("confirm window tests passed");
}
