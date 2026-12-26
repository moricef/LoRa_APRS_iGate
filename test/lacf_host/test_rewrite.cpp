// Host check of LACF::rewrite against the reference relay, on a TNC2 corpus.
// Build and run: see test/lacf_host/run.sh
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "hb3.h"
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

static std::vector<uint8_t> unhex(const std::string& text) {
    std::vector<uint8_t> result;
    for (size_t i = 0; i < text.size(); i += 2)
        result.push_back(static_cast<uint8_t>(std::stoul(text.substr(i, 2), nullptr, 16)));
    return result;
}

static void checkOpaque(const std::string& input, const std::string& expected) {
    auto packet = unhex(input);
    std::string front, key, key2, text;
    Tuples tuples;
    CHECK(LACF::decode(packet.data(), packet.size(), text, tuples) < 0 && text.empty(), "opaque exporte", input);
    CHECK(LACF::relayHeader(packet.data(), packet.size(), front, key), "entete du relais", input);
    const auto at = front.find(",WIDE1-1:");
    if (at == std::string::npos) { ++failures; return; }
    front.replace(at, 9, ",N0RLY-1*:");
    std::vector<uint8_t> out;
    const std::string local{char(50+33), char(20+33), char(45+33), char(10+33)};
    CHECK(LACF::rewrite(packet, front, "N0RLY-1", local, out, nullptr, true) &&
          out == unhex(expected), "octets du relais opaque", input);
    CHECK(LACF::relayHeader(out.data(), out.size(), front, key2) && key == key2, "identite apres relais", input);
    packet.back() ^= 1;
    CHECK(!LACF::relayHeader(packet.data(), packet.size(), front, key), "CRC invalide relaye", input);
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: test_rewrite <corpus TNC2>\n";
        return 2;
    }
    if (!LACF::start()) return 2;
    checkOpaque("3cff0310805994a62c6409000dfd3e6f6b",
                "3cff0318805994a62c64a159a392e8000dfd3e6f6b32142d0a81");
    checkOpaque("3cff03138f5995b9577f800897a98409091dbf6db2ecf2505c5b447530010aec9fccb885b56dd1b7",
                "3cff031b8f5995b9577f800897a984a159a392e8091dbf6db2ecf2505c5b447530010aec9fccb885b56dd1b732142d0a81");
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
        CHECK(LACF::isFrame(frame.data(), frame.size()), "selection decodeur dev.2", pkt);
        CHECK(LACF::decode(frame.data(), frame.size() - 1, text, got) < 0,
              "troncature contenu acceptee", pkt);
        // Changing V without recalculating the CRC must fail even for plain content.
        hb3_info_t layout; char layoutText[700];
        CHECK(hb3_decode(frame.data(), frame.size(), layoutText, sizeof layoutText, &layout) > 0,
              "description dev.2", pkt);
        std::vector<uint8_t> changed = frame;
        changed[layout.content_start + (layout.cc == 0 ? 2 : 1)] ^= 1;
        CHECK(LACF::decode(changed.data(), changed.size(), text, got) < 0,
              "CRC modifie accepte", pkt);
        for (uint8_t version : {uint8_t(0x01), uint8_t(0x02), uint8_t(0xc1), uint8_t(0xc2), uint8_t(0x11), uint8_t(0x28)}) {
            changed = frame; changed[layout.content_start] = version;
            CHECK(LACF::decode(changed.data(), changed.size(), text, got) < 0,
                  "V modifie sans CRC accepte", pkt);
        }
        (info.cc == 0 ? ppm : raw)++;
        // Two reference hops, and our rewrite must give the same bytes at each.
        std::vector<uint8_t> cur = frame;
        const char* calls[2] = {"F4MLV-15", "F4MLV-2"};
        const uint8_t* values[2] = {t1, t2};
        const size_t contentLen = [&] { hb3_info_t i; char b[700]; hb3_decode(frame.data(), frame.size(), b, sizeof b, &i); return frame.size() - i.front_len; }();
        std::vector<uint8_t> content(frame.end() - contentLen, frame.end());
        for (int h = 0; h < 2; h++) {
            uint8_t ref[300];
            size_t rn = hb3_relay(cur.data(), cur.size(), calls[h], values[h], ref, sizeof ref);
            if (rn == 0) break;
            std::string relayed; Tuples refTuples;
            CHECK(LACF::decode(ref, rn, relayed, refTuples) > 0, "decodage du relais de reference", pkt);
            std::vector<uint8_t> mine;
            std::string local;
            for (int k = 0; k < 4; ++k) local.push_back(static_cast<char>(values[h][k] + 33));
            CHECK(LACF::rewrite(cur, relayed, calls[h], local, mine), "rewrite refuse", pkt);
            CHECK(mine.size() == rn && !memcmp(mine.data(), ref, rn), "octets differents de hb3_relay", pkt);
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
    CHECK(cutRejected == cutTotal && cutTotal > 0, "troncature RXT acceptee", "");
    CHECK(encoded > 0, "aucune trame encodee dans le corpus", argv[1]);
    // Refusals.
    std::vector<uint8_t> f, o;
    const std::string base = "F4MLV-2>APLRG1,WIDE1-1:>hello world status text for the test";
    CHECK(LACF::encode(base, {}, f), "encode base", base);
    CHECK(!LACF::rewrite(f, "F4MLV-2>APLRG1,F4MLV-15*:>hello world status text for the tesX", "F4MLV-15", "", o), "information changee acceptee", "");
    CHECK(!LACF::rewrite(f, "F4MLV-3>APLRG1,F4MLV-15*:>hello world status text for the test", "F4MLV-15", "", o), "source changee acceptee", "");
    CHECK(!LACF::rewrite(f, "F4MLV-2>APRS,F4MLV-15*:>hello world status text for the test", "F4MLV-15", "", o), "destination changee acceptee", "");
    CHECK(!LACF::rewrite(f, "F4MLV-2>APLRG1,WIDE1-2:>hello world status text for the test", "F4MLV-15", "", o), "WIDE1-2 accepte", "");
    CHECK(LACF::pathAllowed("A>B,WIDE1-2:x") && LACF::pathAllowed("A>B,WIDE21:x") &&
          !LACF::pathAllowed("A*>B:x") && !LACF::pathAllowed("A>B*:x"), "pathAllowed", "");
    NATIVE_APRS::RxtTuple high{7, {'a','b','c','d'}}, low{0, {'e','f','g','h'}};
    size_t dropped = 9; Tuples g; std::string t;
    const std::string eight = "F4MLV-2>APLRG1,A1*,A2*,A3*,A4*,A5*,A6*,A7*,A8*:>hello world status text for the test";
    CHECK(LACF::encode(eight, {high, low}, o, &dropped) && dropped == 1, "indice 7 non ecarte", eight);
    CHECK(LACF::decode(o.data(), o.size(), t, g) > 0 && g.size() == 1 && g[0].index == 0 && !memcmp(g[0].tuple, "efgh", 4), "tuple indice 0", eight);
    CHECK(!LACF::encode(eight, {low,low}, o), "indice duplique accepte", "");
    const uint8_t draft[] = {0x3c, 0xff, 0x02, 0}, dev2[] = {0x3c, 0xff, 0x03, 0};
    CHECK(!LACF::isFrame(draft, 4) && LACF::isFrame(dev2, 4), "isFrame", "");
    NATIVE_APRS::RxtState snapshot;
    CHECK(LACF::transmitFormat(3, nullptr) == 3 && LACF::transmitFormat(3, &snapshot) == 0, "texte", "");
    snapshot.native = true;
    CHECK(LACF::transmitFormat(3, &snapshot) == 1, "draft 0", "");
    snapshot.lacfFrame = f;
    CHECK(LACF::transmitFormat(3, &snapshot) == 3, "relais 03", "");
    for (int configured = 0; configured < 3; configured++) {
        CHECK(LACF::transmitFormat(configured, &snapshot) == 3, "relais 03, station en texte ou natif", "");
        CHECK(LACF::transmitFormat(configured, nullptr) == configured, "emission propre", "");
    }
    uint8_t cap[4];
    CHECK(LACF::capability(5, 12, 125000, 5, -9, 434855000, cap) &&
          LACF::hex(cap, 4) == "a0746e30", "annonce de capacites", "");
    CHECK(!LACF::capability(5, 12, 7800, 5, -9, 434855000, cap), "BW inconnue", "");
    const std::string original = "N0CALL>APLRG1,N0ONE*,WIDE1-1:>ok";
    const std::string relayed = "N0CALL>APLRG1,N0ONE*,N0TWO*:>ok";
    hb3_rxt_t partial = {1, {0}, {{89,89,93,127}}};
    uint8_t rawFrame[255];
    size_t n = hb3_encode_cap(original.data(), original.size(), &partial, cap, rawFrame, sizeof rawFrame, nullptr);
    LACF::Info received;
    CHECK(n && LACF::decode(rawFrame, n, t, g, &received) > 0 && t == original && g.empty() &&
          received.incompleteTuples == 1 && received.hasCapability, "tuple incomplet dans le texte", "");
    bool sent = false;
    std::vector<uint8_t> wire(rawFrame, rawFrame+n);
    CHECK(LACF::rewrite(wire, relayed, "N0TWO", "ABCD", o, &sent) && sent, "relais avec mesure", "");
    hb3_info_t details; char output[700];
    CHECK(hb3_decode(o.data(), o.size(), output, sizeof output, &details) > 0 &&
          details.rxt.n == 2 && !memcmp(details.rxt.t[0], partial.t[0], 4) &&
          details.has_cap && !memcmp(details.cap, cap, 4), "mesure ou annonce alteree", "");
    CHECK(LACF::rewrite(wire, relayed, "N0TWO", "", o, &sent) && !sent &&
          hb3_decode(o.data(), o.size(), output, sizeof output, &details) > 0 &&
          details.rxt.n == 1, "relais sans mesure", "");
    const std::string moved = "N0CALL>APLRG1,N0ONE,N0TWO*:>ok";
    CHECK(LACF::rewrite(wire, moved, "N0TWO", "ABCD", o, &sent) && sent &&
          hb3_decode(o.data(), o.size(), output, sizeof output, &details) > 0 &&
          details.rxt.n == 2 && !memcmp(details.rxt.t[0], partial.t[0], 4), "asterisque deplace", "");
    std::string header, key;
    CHECK(!LACF::relayHeader(wire.data(), wire.size(), header, key), "trame connue en relais opaque", "");
    std::vector<uint8_t> bad = f; bad[3] |= 0x04;
    CHECK(LACF::decode(bad.data(), bad.size(), t, g) < 0, "bit reserve accepte", "");
    printf("lignes=%ld encodees=%ld ppm=%ld brut=%ld sauts=%ld coupes_rxt_rejetees=%ld/%ld echecs=%ld\n",
           lines, encoded, ppm, raw, hops, cutRejected, cutTotal, failures);
    return failures ? 1 : 0;
}
