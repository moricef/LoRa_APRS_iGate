#include "gps_fix.h"

#include <cstdio>
#include <ctime>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int main() {
    using namespace GPS_Fix;
    CHECK(isGood(true, 0, 6, 1.2f, 43.0, 1.5));
    CHECK(isGood(true, 10000, 6, 5.0f, 43.0, 0.0));     // on the Greenwich meridian
    CHECK(!isGood(false, 0, 9, 1.0f, 43.0, 1.5));
    CHECK(!isGood(true, 10001, 9, 1.0f, 43.0, 1.5));
    CHECK(!isGood(true, 0, 5, 1.0f, 43.0, 1.5));
    CHECK(!isGood(true, 0, 9, 5.1f, 43.0, 1.5));
    CHECK(!isGood(true, 0, 9, 0.0f, 43.0, 1.5));        // HDOP never received
    CHECK(!isGood(true, 0, 9, 1.0f, 0.0, 0.0));

    for (time_t t = 1767225600; t < 3471292800LL; t += 40013) {     // 2026 to 2079
        struct tm u;
        gmtime_r(&t, &u);
        if (toEpoch(u.tm_year + 1900, u.tm_mon + 1, u.tm_mday, u.tm_hour, u.tm_min, u.tm_sec) != t) { CHECK(!"toEpoch"); break; }
    }
    CHECK(toEpoch(2000, 0, 0, 0, 0, 0) == 0);           // receiver without a date
    CHECK(toEpoch(2006, 12, 29, 12, 0, 0) == 0);        // GPS week rollover
    CHECK(toEpoch(2026, 12, 31, 23, 59, 60) == 0);      // leap second

    CHECK(timeNow(1798554000, true, 250000) == 1798554000250000LL);
    CHECK(timeNow(1798554000, true, 5000) == 0);        // pulse of the next second
    CHECK(timeNow(1798554000, true, 1200000) == 0);     // missing pulse
    CHECK(timeNow(1798554000, true, -1) == 0);          // no pulse yet
    CHECK(timeNow(1798554000, false, 0) == 1798554000000000LL);
    CHECK(timeNow(0, false, 0) == 0);
    std::printf("%s\n", failures ? "FAILED" : "gps_fix: all tests passed");
    return failures != 0;
}
