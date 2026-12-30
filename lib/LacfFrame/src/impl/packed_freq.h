/* build_freq over the packed tables written by tools/lacf/pack_tables.py (format described there).
 * Same results as the reference in aprs_ppm.c with the unpacked table. The last contexts are kept
 * unpacked in static memory, so calls must not overlap. */
#include <string.h>

#define PK_BITS 15                              /* longest code */

typedef struct {
    int       id;                               /* context number within its order, -1 when empty */
    int       n;
    int       child;                            /* number of the first child context */
    uint32_t  used;
    uint8_t  *sym, *cnt, *flag;                 /* sorted by falling count, then symbol */
} pk_ctx_t;

#define PK_SLOTS 7                              /* 1 + 3 + 2 + 1, by order */
static uint8_t  pk_store[3 * (PK_MAX0 + 3 * PK_MAX1 + 2 * PK_MAX2 + PK_MAX3)];
static pk_ctx_t pk_slot[PK_SLOTS];
static uint32_t pk_clock;

static void pk_init(void)
{
    static const uint8_t order[PK_SLOTS] = {0, 1, 1, 1, 2, 2, 3};
    static const uint16_t size[4] = {PK_MAX0, PK_MAX1, PK_MAX2, PK_MAX3};
    uint8_t *p = pk_store;
    int i;
    for (i = 0; i < PK_SLOTS; i++) {
        int m = size[order[i]];
        pk_slot[i].id = -1;
        pk_slot[i].sym = p; pk_slot[i].cnt = p + m; pk_slot[i].flag = p + 2 * m;
        p += 3 * m;
    }
    pk_clock = 1;
}

static int pk_bit(uint32_t *pos)
{
    int b = (PK_DATA[*pos >> 3] >> (7 - (*pos & 7))) & 1;
    ++*pos;
    return b;
}

static int pk_symbol(uint32_t *pos, int code)   /* canonical Huffman, one bit at a time */
{
    const uint8_t *count = PK_CODES + PK_CODE[code], *symbols = count + PK_BITS;
    int value = 0, first = 0, index = 0, len;
    for (len = 0; len < PK_BITS; len++) {
        int n = count[len];
        value |= pk_bit(pos);
        if (value - first < n) return symbols[index + value - first];
        index += n;
        first = (first + n) << 1;
        value <<= 1;
    }
    return 0;                                   /* not reached with a generated table */
}

/* Unpack context id of order k, whose suffix context is up (NULL for order 0). */
static pk_ctx_t *pk_load(int k, int id, const pk_ctx_t *up)
{
    static const uint8_t first[5] = {0, 1, 4, 6, 7};
    pk_ctx_t *c = NULL;
    const uint8_t *a;
    uint32_t pos;
    int i, skip;
    for (i = first[k]; i < first[k + 1]; i++) {
        if (pk_slot[i].id == id) { pk_slot[i].used = ++pk_clock; return &pk_slot[i]; }
        if (c == NULL || pk_slot[i].used < c->used) c = &pk_slot[i];
    }
    a = PK_ANCHORS + 5 * (PK_START[k] + id / PK_STEP[k]);
    pos = ((uint32_t)a[0] << 16) | ((uint32_t)a[1] << 8) | a[2];
    c->child = (a[3] << 8) | a[4];
    c->id = id; c->used = ++pk_clock; c->n = 0;
    for (skip = id % PK_STEP[k]; skip >= 0; skip--) {
        int n = pk_symbol(&pos, k), rank = -1;
        int code = 8 + 3 * (k ? k - 1 : 0) + (n == 1 ? 0 : n < 9 ? 1 : 2);
        for (i = 0; i < n; i++) {
            int count, flag, s, j;
            rank += 1 + pk_symbol(&pos, 4 + k);
            count = pk_symbol(&pos, code);
            flag = k < 3 ? pk_bit(&pos) : 0;
            if (skip) { c->child += flag; continue; }
            s = up ? up->sym[rank] : rank;
            for (j = c->n++; j > 0 && (c->cnt[j - 1] < count || (c->cnt[j - 1] == count && c->sym[j - 1] > s)); j--) {
                c->sym[j] = c->sym[j - 1]; c->cnt[j] = c->cnt[j - 1]; c->flag[j] = c->flag[j - 1];
            }
            c->sym[j] = (uint8_t)s; c->cnt[j] = (uint8_t)count; c->flag[j] = (uint8_t)flag;
        }
    }
    return c;
}

/* The context made of the k bytes before end, or NULL. */
static pk_ctx_t *pk_find(int k, const uint8_t *end)
{
    const pk_ctx_t *prefix;
    int i, id, s;
    if (k == 0) return pk_load(0, 0, NULL);
    prefix = pk_find(k - 1, end - 1);
    if (prefix == NULL) return NULL;
    s = end[-1];
    for (i = 0; i < prefix->n && prefix->sym[i] != s; i++) { }
    if (i == prefix->n || !prefix->flag[i]) return NULL;
    for (id = prefix->child, i = 0; i < prefix->n; i++) id += prefix->flag[i] && prefix->sym[i] < s;
    return pk_load(k, id, pk_find(k - 1, end));
}

/* floor(p * 65280 / 2^32) for a 32 bit p, without a 64 bit multiply. */
static uint32_t pk_scale(uint32_t p)
{
    uint32_t a = (p >> 16) * 65280u, b = (p & 0xFFFFu) * 65280u;
    return (a + (b >> 16)) >> 16;
}

static uint32_t build_freq(const uint8_t *hist, size_t pos, uint16_t *freq,
                           const uint8_t *ref, size_t ref_len)
{
    uint32_t pr[256], cnt[256], floor_share, total = 0;
    uint64_t rem = 0xFFFFFFFFull;
    int k = pos < (size_t)APRS_PPM_ORDER ? (int)pos : APRS_PPM_ORDER, s;
    if (!pk_clock) pk_init();
    memset(pr, 0, sizeof pr);
    for (; k >= 0 && rem > 0; k--) {
        const pk_ctx_t *c = pk_find(k, hist + pos);
        uint32_t u = 0, n = 0, denom, r32, qd, rd;
        int i;
        if (ref == NULL) {
            if (c == NULL) continue;
            u = (uint32_t)c->n;
            for (i = 0; i < c->n; i++) n += c->cnt[i];
            denom = n + u;                      /* below 65536: at most 256 counts of 255 */
            r32 = (uint32_t)rem; qd = r32 / denom; rd = r32 % denom;
            for (i = 0; i < c->n; i++) pr[c->sym[i]] += qd * c->cnt[i] + rd * c->cnt[i] / denom;
            rem = (uint64_t)qd * u + rd * u / denom;
            continue;
        }
        memset(cnt, 0, sizeof cnt);             /* primed frames: the reference's arithmetic */
        if (c != NULL) for (i = 0; i < c->n; i++) cnt[c->sym[i]] = c->cnt[i];
        {
            size_t r;
            for (r = (size_t)k; r < ref_len; r++)
                if (!memcmp(ref + r - k, hist + pos - k, (size_t)k)) cnt[ref[r]] += APRS_PPM_PRIME_WEIGHT;
        }
        for (s = 0; s < 256; s++) if (cnt[s]) { u++; n += cnt[s]; }
        if (u == 0) continue;
        denom = n + u;
        for (s = 0; s < 256; s++) if (cnt[s]) pr[s] += (uint32_t)((rem * cnt[s]) / denom);
        rem = (rem * u) / denom;
    }
    floor_share = (uint32_t)(rem >> 8);
    for (s = 0; s < 256; s++) {
        uint32_t f = 1 + pk_scale(pr[s] + floor_share);
        freq[s] = (uint16_t)f;
        total += f;
    }
    return total;
}
