/* One build_freq per object: PACKED reads the packed table, otherwise the reference code reads
 * the original one. MODEL and NAME come from the command line. */
#include <stdint.h>
#include <string.h>
#define STR2(x) #x
#define STR(x) STR2(x)
#define CAT2(a, b) a##b
#define CAT(a, b) CAT2(a, b)
#define aprs_ppm_model_version_value CAT(NAME, _version)
#define aprs_ppm_orders CAT(NAME, _orders)
#define aprs_ppm_symbols CAT(NAME, _symbols)
#define aprs_ppm_counts CAT(NAME, _counts)
#define aprs_ppm_model_version CAT(NAME, _a)
#define aprs_ppm_is_compressed_frame CAT(NAME, _b)
#define aprs_ppm_encode_frame CAT(NAME, _c)
#define aprs_ppm_decode_frame CAT(NAME, _d)
#define aprs_ppm_crc8 CAT(NAME, _e)
#define aprs_ppm_text_check CAT(NAME, _f)
#define aprs_ppm_station_id CAT(NAME, _g)
#define aprs_ppm_is_primed_frame CAT(NAME, _h)
#define aprs_ppm_encode_primed CAT(NAME, _i)
#define aprs_ppm_primed_header CAT(NAME, _j)
#define aprs_ppm_decode_primed CAT(NAME, _k)
#ifdef PACKED
#include STR(MODEL)
#define APRS_PPM_FAST_BUILD_FREQ "packed_freq.h"
#include "impl/aprs_ppm.c"
#else
#include "impl/aprs_ppm.c"
#include STR(MODEL)
/* Bytes of context i of order k, sorted by key; returns 0 past the last one. */
int CAT(NAME, _context)(int k, uint32_t i, uint8_t *out)
{
    if (i >= aprs_ppm_orders[k].num_contexts) return 0;
    memcpy(out, aprs_ppm_orders[k].keys + 3 * i + 3 - k, (size_t)k);
    return 1;
}
#endif
uint32_t CAT(NAME, _freq)(const uint8_t *h, size_t pos, uint16_t *f, const uint8_t *r, size_t n) { return build_freq(h, pos, f, r, n); }
int CAT(NAME, _value)(void) { return aprs_ppm_model_version_value; }
