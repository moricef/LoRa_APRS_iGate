#include "rf_test_engine.h"
#include "lora_frame_type.h"

#include <cstdlib>
#include <iostream>
#include <vector>

using RF_TEST::Engine;

static void check(bool ok, const std::string& what) {
    if (!ok) { std::cerr << "FAIL: " << what << "\n"; std::exit(1); }
}
static void same(const std::string& got, const std::string& want) {
    check(got == want, "got \"" + got + "\", want \"" + want + "\"");
}

struct Run { std::vector<uint32_t> starts; uint32_t endedAt = 0; };

// Main loop simulation: each frame blocks for its air time.
static Run run(Engine& e, uint32_t from, uint32_t limit, uint32_t frameMs, bool free = true) {
    Run r;
    uint32_t t = from;
    while (t - from < limit) {
        if (e.poll(t, false, !free)) { r.starts.push_back(t); t += frameMs; e.sent(true); }
        else t += 20;
        if (!e.busy()) { r.endedAt = t; break; }
    }
    return r;
}

static Engine sf12() {
    Engine e;
    e.setAirtimes(RF_TEST::airtimeMs(12, 125000, 5, RF_TEST::kFrameBytes),
                  RF_TEST::airtimeMs(12, 125000, 5, RF_TEST::kCommandBytes));
    return e;
}
static Engine simple() { Engine e; e.setAirtimes(1000, 2000); return e; }     // minimum silence: 5 s

int main() {
    // Reference values of the Semtech calculator.
    check(RF_TEST::airtimeMs(7, 125000, 5, 10) == 42, "SF7 air time");
    check(RF_TEST::airtimeMs(12, 125000, 5, 10) == 992, "SF12 air time");

    // Frame: fixed size, unknown type, dropped by the text reader.
    const std::string f = RF_TEST::frame("N0CALL-10", "TESTSITE", 7);
    check(f.size() == RF_TEST::kFrameBytes, "frame size");
    check(f.compare(3, 28, "N0CALL-10 TESTSITE RF TEST 7") == 0, "frame content");
    check(!LORA_FRAME::mayReadAsText(reinterpret_cast<const uint8_t*>(f.data()), f.size()), "frame ignored by stations");
    check(RF_TEST::frame("N0CALL-10", "TACTICALX", 4294967295U).size() == RF_TEST::kFrameBytes, "longest frame");

    // Syntax and limits.
    {
        Engine e = simple();
        for (const char* bad : {"", "BURST,", "BURST,5", "BURST,5,10", "BURST,5,10,30,1", "BURST,5,10,30 ", "BURST,-5,10,30",
                                "BURST,5,,30", "BURST,0,10,30", "BURST,40,10,30", "BURST,5,10,0030", "BURSTS", "GO"}) {
            same(e.process(bad, 0, nullptr), "TEST BAD COMMAND");
            check(!e.busy(), "refused command starts nothing");
        }
        same(e.process("BURST,5,10,301", 0, nullptr), "TEST MAX TOTAL=300");
        same(e.process("BURST,11,10,30", 0, nullptr), "TEST MAX ON=10");
        same(e.process("BURST,5,0,30", 0, nullptr), "TEST BAD COMMAND");
        same(e.process("BURST,5,10,30", 0, "TEST REFUSED OTA"), "TEST REFUSED OTA");
        same(e.process("?", 0, nullptr), "TEST OFF");
        same(e.process("STOP", 0, nullptr), "TEST NOT RUNNING");
        check(!e.busy() && !e.poll(100000, false, false), "idle engine never transmits");
        same(e.process("burst,5,10,180", 0, nullptr), "TEST BURST 5/10 TOTAL=180");
        Engine slow; slow.setAirtimes(2500, 2000);
        same(slow.process("BURST,2,10,30", 0, nullptr), "TEST MIN ON=3");
    }
    // SF12: the default silence grows to let a whole command in.
    {
        Engine e = sf12();
        check(e.minimumOff() > 5, "SF12 minimum silence");
        const uint32_t off = e.minimumOff() > 10 ? e.minimumOff() : 10;
        same(e.process("BURST", 0, nullptr), "TEST BURST 5/" + std::to_string(off) + " TOTAL=30");
    }
    // Complete test, control lost: it ends alone. Also across a millis() wrap.
    for (uint32_t origin : {uint32_t(0), uint32_t(0) - 15000U}) {
        Engine e = simple();
        e.process("BURST,5,10,30", origin, nullptr);
        same(e.process("?", origin, nullptr), "TEST STARTING");
        Run r = run(e, origin, 600000, 1000);
        check(!e.busy() && std::string(e.lastEnd()) == "complete", "ends by itself");
        check(r.starts.size() == 10, "two bursts of five frames, got " + std::to_string(r.starts.size()));
        check(r.starts[0] - origin >= 4000, "the answer and its repeat go first");
        check(r.starts[5] - r.starts[4] >= 11000, "silence between bursts");
        check(r.starts.back() + 1000 - r.starts[0] <= 30000, "nothing after the total");
        check(!e.poll(r.endedAt + 500000, false, false), "nothing later");
    }
    // Longest test stays within the limit, with 1 s silences: 9 s on, 1 s off.
    {
        Engine e = simple();
        same(e.process("BURST,9,1,300", 0, nullptr), "TEST BURST 9/1 TOTAL=300 NO REMOTE STOP");
        Run r = run(e, 0, 600000, 1000);
        check(!e.busy() && r.starts.back() + 1000 - r.starts[0] <= 300000, "300 s limit");
        check(r.starts.size() == 270, "9 frames in each of 30 cycles, got " + std::to_string(r.starts.size()));
        same(e.process("BURST,5,5,30", 0, nullptr), "TEST BURST 5/5 TOTAL=30");
    }
    // Another radio setting: checked, then used for the frame size and timing.
    {
        Engine e = simple();
        e.setRadioCheck(433775000, nullptr);
        same(e.process("BURST,5,10,30,433775,500,7", 0, nullptr), "TEST BAD RADIO");       // no check set
        e.setRadioCheck(433775000, [](const RF_TEST::Radio& r) { return r.sf >= 7; });
        for (const char* bad : {"BURST,5,10,30,433775", "BURST,5,10,30,433775,500", "BURST,5,10,30,433775,500,7,1",
                                "BURST,5,10,30,433.775,500,7", "BURST,5,10,30,433775,100,7", "BURST,5,10,30,433775,500,4",
                                "BURST,5,10,30,433775,500,13", "BURST,5,10,30,0,500,7", "BURST,5,10,30,43377500,500,7"})
            same(e.process(bad, 0, nullptr), "TEST BAD COMMAND");
        same(e.process("BURST,5,10,30,443776,500,7", 0, nullptr), "TEST MAX SHIFT=10MHZ");
        same(e.process("BURST,5,10,30,423774,500,7", 0, nullptr), "TEST MAX SHIFT=10MHZ");
        same(e.process("BURST,5,10,30,433775,500,5", 0, nullptr), "TEST BAD RADIO");
        same(e.process("BURST,1,10,30,433775,62,12", 0, nullptr), "TEST MIN ON=5");
        check(!e.busy() && !e.radio().custom(), "refused settings leave nothing behind");
        same(e.process("BURST,9,1,200,434500,500,7", 0, nullptr), "TEST BURST 9/1 TOTAL=200 NO REMOTE STOP");
        check(e.radio().frequencyHz == 434500000 && e.radio().bandwidthHz == 500000 && e.radio().sf == 7, "setting kept");
        check(e.frameSize() == RF_TEST::kLongFrameBytes, "long frames on a fast setting");
        check(RF_TEST::frame("N0CALL-10", "TESTSITE", 7, e.frameSize()).size() == RF_TEST::kLongFrameBytes, "long frame size");
        e.stop("test");
        e.process("BURST,5,10,30,433775,62,7", 0, nullptr);
        check(e.radio().bandwidthHz == 62500, "62.5 kHz");
        e.stop("test");
        e.process("BURST", 0, nullptr);
        check(!e.radio().custom() && e.frameSize() == RF_TEST::kFrameBytes, "service setting again");
    }
    // Stop during a silence, repeated commands, status.
    {
        Engine e = simple();
        e.process("BURST,5,10,60", 0, nullptr);
        Run r = run(e, 0, 12000, 1000);
        const uint32_t t = 12000;
        check(e.busy() && !e.transmitting(), "in a silence");
        same(e.process("?", t, nullptr), "TEST ON LEFT=" +
             std::to_string((60000 - (t - r.starts[0]) + 999) / 1000) + " FRAMES=5");
        same(e.process("BURST,5,10,180", t, nullptr), e.process("?", t, nullptr));     // never extended
        same(e.process("STOP", t, nullptr), "TEST STOPPED");
        same(e.process("STOP", t, nullptr), "TEST NOT RUNNING");
        check(run(e, t, 100000, 1000).starts.empty(), "stopped means silent");
        same(e.process("BURST,5,10,30", t, nullptr), "TEST BURST 5/10 TOTAL=30");
    }
    // A frame being received at the end of a silence delays the burst, not the end.
    {
        Engine e = simple();
        e.process("BURST,5,10,30", 0, nullptr);
        run(e, 0, 12000, 1000);
        Run r = run(e, 12000, 100000, 1000, false);
        check(r.starts.empty() && !e.busy(), "busy channel: no burst, ends on time");
    }
    // A whole silence follows an answer, but the end does not move.
    {
        Engine e = simple();
        e.process("BURST,5,10,60", 0, nullptr);
        const uint32_t first = run(e, 0, 12000, 1000).starts[0];
        check(!e.poll(18000, true, false), "answer queued in the silence");
        Run r = run(e, 21000, 100000, 1000);      // sending it took 3 s
        check(r.starts[0] >= 31000, "listens for a whole silence after its answer");
        check(r.starts.back() + 1000 - first <= 60000 && r.endedAt - first <= 60100, "end unchanged");
        e.process("BURST,5,10,60", 0, nullptr);
        run(e, 0, 12000, 1000);
        uint32_t t = 12000;
        while (e.busy() && t < 200000) { e.poll(t, true, false); t += 20; }
        check(!e.busy() && t - first <= 60100, "ends even while answering");
    }
    // The answer never leaves: the test does not start later on its own.
    {
        Engine e = simple();
        e.process("BURST", 0, nullptr);
        check(run(e, 0, 70000, 1000, false).starts.empty() && !e.busy(), "start abandoned");
    }
    // Radio error.
    {
        Engine e = simple();
        e.process("BURST", 0, nullptr);
        uint32_t t = 0;
        while (!e.poll(t, false, false)) t += 20;
        e.sent(false);
        check(!e.busy() && std::string(e.lastEnd()) == "radio error", "stops on a radio error");
    }
    std::cout << "rf_test: ok\n";
}
