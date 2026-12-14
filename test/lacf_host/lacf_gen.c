/* Bench helper. enc <tnc2> [idx:a,b,c,d ...] prints the frame in hex; info <hex> prints "front_len end cc". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hb3.h"
#include "tocall_dev2.h"
int main(int argc, char **argv) {
    uint8_t f[300]; char t[700]; hb3_info_t in; hb3_rxt_t r; size_t n, i; int k;
    hb3_set_list(DEV2_DESTINATIONS, DEV2_COUNT); memset(&r, 0, sizeof r);
    if (argc >= 3 && !strcmp(argv[1], "enc")) {
        for (k = 3; k < argc; k++) { int a, b, c, d, e; if (r.n >= HB3_MAX_TUPLES || sscanf(argv[k], "%d:%d,%d,%d,%d", &a, &b, &c, &d, &e) != 5) return 2;
            r.idx[r.n] = (uint8_t)a; r.t[r.n][0] = (uint8_t)b; r.t[r.n][1] = (uint8_t)c; r.t[r.n][2] = (uint8_t)d; r.t[r.n][3] = (uint8_t)e; r.n++; }
        n = hb3_encode(argv[2], strlen(argv[2]), r.n ? &r : NULL, f, sizeof f, NULL);
        if (!n) return 1;
        for (i = 0; i < n; i++) printf("%02x", f[i]);
        puts(""); return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "info")) {
        n = strlen(argv[2]) / 2; if (n > sizeof f) return 2; for (i = 0; i < n; i++) { unsigned v; sscanf(argv[2] + 2 * i, "%2x", &v); f[i] = (uint8_t)v; }
        if (hb3_decode(f, n, t, sizeof t, &in) <= 0) return 1;
        printf("%zu %zu %d\n", in.front_len, in.has_rxt ? n - 4 * (size_t)in.rxt.n - 1 : n, in.cc); return 0;
    }
    return 2;
}
