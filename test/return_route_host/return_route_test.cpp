#include "aprs_return_route.h"
#include "packet_dedup.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int failures = 0;
const std::vector<std::string> aliases{"WIDE", "ARIEG"};

void expect(bool ok, const char* label) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", label);
    if (!ok) ++failures;
}

void observationsTest() {
    using namespace APRS_RETURN_ROUTE;
    Observations observed;
    PACKET_DEDUP::Cache dedup;
    Result selected;
    const auto receive = [&](const std::string& path, const std::string& payload,
                             uint32_t when) {
        const auto route = derive("N7UV-4>APLRT1" + path + ":" + payload,
                                  "N7UV-44", "TSRXBX", aliases);
        const bool first = dedup.claim("N7UV-4", payload, PACKET_DEDUP::RETURN_ROUTE, when);
        observed.observe(route, when, 60000, first);
        if (first && route.valid) selected = route;
    };
    receive("", ">one", 100);
    receive(",SOMTNP*", ">one", 200);
    expect(observed.primary.route.valid && observed.primary.route.path.empty() &&
           observed.alternative.route.path == "SOMTNP", "direct and duplicate relay observed separately");
    expect(selected.valid && selected.path.empty(), "duplicate does not replace selected DIRECT");
    const auto reflected = derive("N7UV-4>APLRT1,N7UV-44,OTHER*:>one", "N7UV-44", "TSRXBX", aliases);
    observed.observe(reflected, 210, 60000, false);
    expect(reflected.traversedSelf && observed.alternative.route.path == "SOMTNP" &&
           observed.alternative.lastSeen == 200, "own implicitly consumed relay cannot teach an alternative");
    for (const char* path : {"n7uv-44*,OTHER*", "tsrxbx,OTHER*"}) {
        const auto loop = derive(std::string("N7UV-4>APLRT1,") + path + ":>one",
                                 "N7UV-44", "TSRXBX", aliases);
        observed.observe(loop, 220, 60000, true);
        expect(loop.traversedSelf && observed.primary.route.path.empty() &&
               observed.alternative.route.path == "SOMTNP", "own used identity rejected even after duplicate window");
    }
    const auto unusedSelf = derive("N7UV-4>APLRT1,SOMTNP*,N7UV-44:>one", "N7UV-44", "TSRXBX", aliases);
    expect(!unusedSelf.traversedSelf, "own unused path element is not a reflected copy");
    receive(",SOMTNP*", ">one", 300);
    expect(observed.alternative.lastSeen == 300 && observed.primary.lastSeen == 100,
           "duplicate refreshes only its own observation");
    receive(",BLACK*", ">one", 400);
    expect(observed.alternative.route.path == "BLACK" && observed.primary.route.path.empty(),
           "third distinct route replaces alternative only");
    receive(",BLACK*", ">two", 500);
    expect(selected.path == "BLACK" && observed.primary.route.path == "BLACK" &&
           observed.alternative.route.valid && observed.alternative.route.path.empty(),
           "new packet keeps existing selection policy and retains old direct observation");
    receive(",BLACK*", ">two", 600);
    expect(observed.primary.lastSeen == 600 && observed.alternative.lastSeen == 100,
           "same primary route cannot occupy both slots");
    receive(",black*", ">two", 650);
    expect(observed.primary.route.path == "BLACK" && observed.primary.lastSeen == 650 &&
           observed.alternative.route.path.empty(), "path identity is case-insensitive without changing transmitted spelling");
    receive(",BAD,BAD*", ">broken", 700);
    expect(observed.primary.route.path == "BLACK" && observed.alternative.route.path.empty() &&
           observed.primary.lastSeen == 650, "malformed route does not change observations or selection");
    observed.expire(60100, 60000);
    expect(observed.primary.route.valid && !observed.alternative.route.valid,
           "alternative expires on its own timestamp");
    observed.observe(derive("N7UV-4>APLRT1,SOMTNP*:>x", "N7UV-44", "TSRXBX", aliases),
                     60500, 60000, false);
    observed.expire(60650, 60000);
    expect(!observed.primary.route.valid && observed.alternative.route.valid,
           "expired primary observation does not promote alternative");
    expect(selected.path == "BLACK", "observation expiry never changes operational selection");
    const auto header = buildLocalReplyHeader("N7UV-44", selected, "WIDE1-1", true);
    expect(header == "N7UV-44>APLRG1,BLACK,RFONLY", "local reply bytes unchanged after observations");
    const std::string internet = "WHOIS>APRS,TCPIP*::N7UV-4  :test{42";
    expect(buildThirdPartyMessage("N7UV-44", selected.path, internet) ==
           "N7UV-44>APLRG1,BLACK:}WHOIS>APRS,TCPIP,N7UV-44*::N7UV-4  :test{42",
           "APRS-IS downlink bytes unchanged after observations");

    Observations wrap;
    wrap.observe(selected, 0xfffffff0U, 100, true);
    wrap.expire(50, 100);
    expect(wrap.primary.route.valid, "timestamp comparison survives millis wrap");
    wrap.expire(84, 100);
    expect(!wrap.primary.route.valid, "wrapped timestamp expires at exact lifetime");
}

void check(const char* label, const char* packet, bool valid, const char* expected) {
    const APRS_RETURN_ROUTE::Result result =
        APRS_RETURN_ROUTE::derive(packet, "N7UV-44", "TSRXBX", aliases);
    const bool ok = result.valid == valid && result.path == expected;
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", label);
    if (!ok) {
        std::printf("        valid/path expected: %d / %s\n"
                    "        valid/path got     : %d / %s\n",
                    valid, expected, result.valid, result.path.c_str());
        ++failures;
    }
}

} // namespace

int main() {
    observationsTest();
    const auto reply = [](const char* label, const char* received,
                          const char* expected) {
        const auto route = APRS_RETURN_ROUTE::derive(received, "N7UV-44", "TSRXBX", aliases);
        const auto header = APRS_RETURN_ROUTE::buildLocalReplyHeader(
            "N7UV-44", route, "WIDE1-1", true);
        const bool ok = header == expected;
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", label);
        if (!ok) ++failures;
    };
    reply("local direct reply ignores beacon path",
          "N7UV-4>APLRT1,WIDE1-1::N7UV-44  :?APRSV{01",
          "N7UV-44>APLRG1,RFONLY");
    reply("local one-hop ACK/reply header",
          "N7UV-4>APLRT1,N7UV-6*,WIDE2-1::N7UV-44  :?APRSV{01",
          "N7UV-44>APLRG1,N7UV-6,RFONLY");
    reply("local two-hop ACK/reply header",
          "N7UV-4>APLRT1,N7UV-6,SOMTNP*,WIDE2-1::N7UV-44  :?APRSV{01",
          "N7UV-44>APLRG1,SOMTNP,N7UV-6,RFONLY");
    reply("RFONLY request still yields a return route",
          "N7UV-4>APLRT1,RFONLY,N7UV-6*,WIDE2-1::N7UV-44  :?APRSV{01",
          "N7UV-44>APLRG1,N7UV-6,RFONLY");
    reply("unknown route uses beacon fallback", "malformed",
          "N7UV-44>APLRG1,WIDE1-1,RFONLY");
    if (APRS_RETURN_ROUTE::buildLocalReplyHeader(
            "N7UV-44", {}, "WIDE1-1", false) != "N7UV-44>APLRG1,WIDE1-1") {
        std::printf("FAIL  Internet sender fallback permits gating\n");
        ++failures;
    }

    check("direct reception", "N7UV-4>APLRT1,WIDE1-1,WIDE2-2:>test", true, "");
    check("canonical two-hop route",
          "N7UV-4>APLRT1,N7UV-6,SOMTNP*,WIDE2-1:>test",
          true, "SOMTNP,N7UV-6");
    check("legacy stars on every used hop",
          "N7UV-4>APLRT1,N7UV-6*,SOMTNP*,WIDE2-1:>test",
          true, "SOMTNP,N7UV-6");
    check("unconsumed regional alias excluded",
          "F4MLV-MC>APLRG1,F4MLV-2*,ARIEG2-1:>test",
          true, "F4MLV-2");
    check("exhausted WIDE2 alias excluded",
          "N7UV-4>APLRT1,SOMTNP*,WIDE2*:>test",
          true, "SOMTNP");
    check("relayed by aliases only teaches no route",
          "N7UV-4>APLRT1,WIDE1*,WIDE2*:>test",
          false, "");
    check("consumed alias alone teaches no route",
          "N7UV-4>APLRT1,WIDE1*,WIDE2-1:>test",
          false, "");
    check("exhausted regional alias excluded",
          "F4MLV-MC>APLRG1,F4MLV-2*,ARIEG2*:>test",
          true, "F4MLV-2");
    check("callsign starting with an alias kept",
          "N7UV-4>APLRT1,WIDEN1*:>test",
          true, "WIDEN1");
    check("own iGate identity excluded",
          "N7UV-4>APLRT1,N7UV-6,N7UV-44*:>test",
          true, "N7UV-6");
    check("own tactical digi identity excluded",
          "N7UV-4>APLRT1,N7UV-6,TSRXBX*:>test",
          true, "N7UV-6");
    check("Internet-only components excluded",
          "N7UV-4>APLRT1,TCPIP,qAR,N7UV-44*:>test",
          true, "");
    check("duplicate relay rejected",
          "N7UV-4>APLRT1,SOMTNP,SOMTNP*:>test",
          false, "");
    check("malformed packet rejected", "N7UV-4 APLRT1:>test", false, "");

    const std::string internetMessage =
        "WHOIS>APRS,TCPIP*,qAC,T2SERVER::N7UV-4  :response{42";
    const std::string routed = APRS_RETURN_ROUTE::buildThirdPartyMessage(
        "N7UV-44", "SOMTNP,N7UV-6", internetMessage);
    const std::string routedExpected =
        "N7UV-44>APLRG1,SOMTNP,N7UV-6:}WHOIS>APRS,TCPIP,N7UV-44*::N7UV-4  :response{42";
    if (routed != routedExpected) {
        std::printf("FAIL  routed third-party message\n        expected: %s\n        got     : %s\n",
                    routedExpected.c_str(), routed.c_str());
        ++failures;
    } else {
        std::printf("PASS  routed third-party message\n");
    }

    const std::string direct = APRS_RETURN_ROUTE::buildThirdPartyMessage(
        "N7UV-44", "", internetMessage);
    const std::string directExpected =
        "N7UV-44>APLRG1:}WHOIS>APRS,TCPIP,N7UV-44*::N7UV-4  :response{42";
    if (direct != directExpected) {
        std::printf("FAIL  direct third-party message\n");
        ++failures;
    } else {
        std::printf("PASS  direct third-party message\n");
    }

    if (!APRS_RETURN_ROUTE::buildThirdPartyMessage(
            "N7UV-44", "SOMTNP,N7UV-6", "not an APRS message").empty()) {
        std::printf("FAIL  malformed Internet message rejected\n");
        ++failures;
    } else {
        std::printf("PASS  malformed Internet message rejected\n");
    }

    if (failures != 0) {
        std::printf("\n%d return-route test(s) failed\n", failures);
        return 1;
    }
    std::printf("\nAll return-route tests passed\n");
    return 0;
}
