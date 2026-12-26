/* The packed tables must give the probabilities of the original ones: every context of every
 * order, in and out of sequence, contexts that do not exist, and a primed reference text. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define DECL(n) uint32_t n##_freq(const uint8_t *, size_t, uint16_t *, const uint8_t *, size_t); int n##_value(void);
DECL(ref_c) DECL(ref_i) DECL(pack_c) DECL(pack_i)
int ref_c_context(int, uint32_t, uint8_t *); int ref_i_context(int, uint32_t, uint8_t *);
typedef uint32_t (*freq_fn)(const uint8_t *, size_t, uint16_t *, const uint8_t *, size_t);
static long tests;
static void same(freq_fn a, freq_fn b, const uint8_t *h, size_t pos, const uint8_t *r, size_t n)
{
    uint16_t x[256], y[256];
    tests++;
    if (a(h, pos, x, r, n) != b(h, pos, y, r, n) || memcmp(x, y, sizeof x)) {
        printf("DIFFERENT pos=%zu context %02x %02x %02x\n", pos, h[0], h[1], h[2]); exit(1);
    }
}
static void model(freq_fn a, freq_fn b, int (*context)(int, uint32_t, uint8_t *))
{
    static const uint8_t primer[] = "LoRa APRS iGate 73 de F4XYZ LoRa APRS";
    uint8_t h[256]; int k; uint32_t i, n;
    for (k = 0; k <= 3; k++) {
        for (n = 0; context(k, n, h); n++) same(a, b, h, (size_t)k, NULL, 0);
        for (i = 0; i < n; i++) { context(k, (uint32_t)rand() % n, h); same(a, b, h, (size_t)k, NULL, 0); }
        for (i = 0; i < 500; i++) { context(k, (uint32_t)rand() % n, h); same(a, b, h, (size_t)k, primer, sizeof primer - 1); }
    }
    for (i = 0; i < 20000; i++) { h[0] = (uint8_t)rand(); h[1] = (uint8_t)(32 + rand() % 95); h[2] = (uint8_t)(32 + rand() % 95); same(a, b, h, 3, NULL, 0); }
    for (i = 0; i < 200; i++) {                       /* running text: contexts follow one another */
        for (k = 0; k < 255; k++) h[k] = (uint8_t)(rand() % 40 ? 32 + rand() % 95 : rand());
        for (k = 0; k < 255; k++) same(a, b, h, (size_t)k, NULL, 0);
    }
}
int main(void)
{
    if (ref_c_value() != pack_c_value() || ref_i_value() != pack_i_value()) return 1;
    model(ref_c_freq, pack_c_freq, ref_c_context);
    model(ref_i_freq, pack_i_freq, ref_i_context);
    printf("packed tables: %ld identical distributions\n", tests);
    return 0;
}
