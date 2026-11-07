// Host check of LACF::rewrite against the reference relay, on a TNC2 corpus.
// Build and run: see test/lacf_host/run.sh
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "hb.h"
#include "lacf_frame.h"
using Tuples = std::vector<NATIVE_APRS::RxtTuple>;

static long failures = 0;
#define CHECK(c, what, pkt) do { if (!(c)) { failures++; if (failures < 20) std::cout << "FAIL " << what << ": " << pkt << "\n"; } } while (0)

// Forces a path the reference relay handles, keeps source, destination, information.
static std::string withPath(const std::string& p, const std::string& path) {
    size_t gt = p.find('>'), colon = p.find(':', gt);
    if (gt == std::string::npos || colon == std::string::npos) return "";
    size_t comma = p.find(',', gt);
    size_t destEnd = comma != std::string::npos && comma < colon ? comma : colon;
    return p.substr(0, destEnd) + "," + path + p.substr(colon);
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: test_rewrite <corpus TNC2>\n";
        return 2;
    }
    if (!LACF::start()) return 2;
    long lines = 0, encoded = 0, hops = 0, ppm = 0, raw = 0, cutRejected = 0, cutTotal = 0;
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) {
        std::cerr << "impossible d'ouvrir le corpus: " << argv[1] << "\n";
        return 2;
    }
    std::string line;
    const uint8_t t1[4] = {10, 20, 30, 40}, t2[4] = {89, 88, 89, 89};
    while (std::getline(in, line)) {
        lines++;
        std::string pkt = withPath(line, "WIDE1-1,WIDE2-2");
        std::vector<uint8_t> frame;
        if (pkt.empty() || !LACF::encode(pkt, {}, frame)) continue;
        encoded++;
        std::string text; Tuples got; LACF::Info info;
        CHECK(LACF::decode(frame.data(), frame.size(), text, got, &info) > 0 && text == pkt, "aller-retour", pkt);
        CHECK(LACF::isFrame(frame.data(), frame.size()), "selection decodeur v2", pkt);
        CHECK(LACF::decode(frame.data(), frame.size() - 1, text, got) < 0,
              "troncature contenu acceptee", pkt);
        // CRC and protocol/table versions are immutable, including for raw content.
        hb_info_t layout; char layoutText[700];
        CHECK(hb_decode(frame.data(), frame.size(), layoutText, sizeof layoutText, &layout) > 0,
              "description v2", pkt);
        std::vector<uint8_t> changed = frame;
        changed[layout.content_start + (layout.cc == 0 ? 2 : 1)] ^= 1;
        CHECK(LACF::decode(changed.data(), changed.size(), text, got) < 0,
              "CRC modifie accepte", pkt);
        for (uint8_t version : {uint8_t(0x01), uint8_t(0x02), uint8_t(0xc1), uint8_t(0xc2), uint8_t(0x11), uint8_t(0x28)}) {
            changed = frame; changed[layout.content_start] = version;
            CHECK(LACF::decode(changed.data(), changed.size(), text, got) < 0,
                  "ancienne version ou table inconnue acceptee", pkt);
        }
        (info.cc == 0 ? ppm : raw)++;
        // Two reference hops, and our rewrite must give the same bytes at each.
        std::vector<uint8_t> cur = frame;
        Tuples expected;
        const char* calls[2] = {"F4MLV-15", "F4MLV-2"};
        const uint8_t* values[2] = {t1, t2};
        const size_t contentLen = [&] { hb_info_t i; char b[700]; hb_decode(frame.data(), frame.size(), b, sizeof b, &i); return frame.size() - i.front_len; }();
        std::vector<uint8_t> content(frame.end() - contentLen, frame.end());
        for (int h = 0; h < 2; h++) {
            uint8_t ref[300];
            size_t rn = hb_relay(cur.data(), cur.size(), calls[h], values[h], ref, sizeof ref);
            if (rn == 0) break;
            std::string relayed; Tuples refTuples;
            CHECK(LACF::decode(ref, rn, relayed, refTuples) > 0, "decodage du relais de reference", pkt);
            std::vector<uint8_t> mine;
            CHECK(LACF::rewrite(cur, relayed, refTuples, mine), "rewrite refuse", pkt);
            CHECK(mine.size() == rn && !memcmp(mine.data(), ref, rn), "octets differents de hb_relay", pkt);
            size_t rx = 4 * refTuples.size() + 1;
            CHECK(mine.size() >= rx + content.size() && std::equal(content.begin(), content.end(), mine.end() - rx - content.size()),
                  "position ou contenu modifie", pkt);
            hops++;
            // A cut inside the RXT block must be refused.
            std::string t3; Tuples g3; cutTotal++;
            if (LACF::decode(mine.data(), mine.size() - 1, t3, g3) <= 0) cutRejected++;
            cur = mine;
        }
    }
    CHECK(encoded > 0, "aucune trame encodee dans le corpus", argv[1]);
    // Refusals.
    std::vector<uint8_t> f, o;
    const std::string base = "F4MLV-2>APLRG1,WIDE1-1:>hello world status text for the test";
    CHECK(LACF::encode(base, {}, f), "encode base", base);
    CHECK(!LACF::rewrite(f, "F4MLV-2>APLRG1,F4MLV-15*:>hello world status text for the tesX", {}, o), "information changee acceptee", "");
    CHECK(!LACF::rewrite(f, "F4MLV-3>APLRG1,F4MLV-15*:>hello world status text for the test", {}, o), "source changee acceptee", "");
    CHECK(!LACF::rewrite(f, "F4MLV-2>APRS,F4MLV-15*:>hello world status text for the test", {}, o), "destination changee acceptee", "");
    CHECK(!LACF::rewrite(f, "F4MLV-2>APLRG1,WIDE1-2:>hello world status text for the test", {}, o), "WIDE1-2 accepte", "");
    CHECK(!LACF::pathAllowed("A>B,WIDE1-2:x") && !LACF::pathAllowed("A>B,WIDE21:x") && LACF::pathAllowed("A>B,WIDE2-1:x"), "pathAllowed", "");
    NATIVE_APRS::RxtTuple high{7, {'a','b','c','d'}}, low{0, {'e','f','g','h'}};
    size_t dropped = 9; Tuples g; std::string t;
    const std::string eight = "F4MLV-2>APLRG1,A1*,A2*,A3*,A4*,A5*,A6*,A7*,A8*:>hello world status text for the test";
    CHECK(LACF::rewrite(f, eight, {high, low}, o, &dropped) && dropped == 1, "indice 7 non ecarte", eight);
    CHECK(LACF::decode(o.data(), o.size(), t, g) > 0 && g.size() == 1 && g[0].index == 0 && !memcmp(g[0].tuple, "efgh", 4), "tuple indice 0", eight);
    // V2 routes all four kinds through the checked codec; a reserved bit is refused.
    const uint8_t k1[] = {0x3c, 0xff, 0x02, 0x01, 0, 0}, k2[] = {0x3c, 0xff, 0x02, 0x02, 0, 0};
    CHECK(LACF::isFrame(k1, 6) && LACF::isFrame(k2, 6), "isFrame", "");
    std::vector<uint8_t> bad = f; bad[3] |= 0x04;
    CHECK(LACF::decode(bad.data(), bad.size(), t, g) < 0, "bit reserve accepte", "");
    printf("lignes=%ld encodees=%ld ppm=%ld brut=%ld sauts=%ld coupes_rxt_rejetees=%ld/%ld echecs=%ld\n",
           lines, encoded, ppm, raw, hops, cutRejected, cutTotal, failures);
    return failures ? 1 : 0;
}
