#include "freq_cal_math.h"

#include <cstdio>
#include <cstring>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int main() {
    using namespace FREQ_CAL;

    // A clock 9 ppm slow, pulses up to 0.5 us off; then one pulse, or all of them, wandering.
    std::vector<double> pulses;
    for (int i = 0; i < int(PULSES); i++) pulses.push_back(i * 999991.0 + ((i * 7) % 11 - 5) * 0.1);
    CHECK(std::fabs(secondLength(pulses) - 999991.0) < 0.05);
    CHECK(secondLength({}) == 0.0 && secondLength({1, 2}) == 0.0);
    std::vector<double> moved = pulses; moved[20] += 4;
    CHECK(secondLength(moved) == 0.0);
    for (int i = 0; i < int(PULSES); i++) moved[i] = pulses[i] + 0.02 * i * i;
    CHECK(secondLength(moved) == 0.0);

    // Bench series of 29 December 2026, raw ESP32 microseconds.
    const std::vector<double> longUs = {8528056, 8528055, 8528055, 8528056, 8528056}, shortUs = {1482996, 1482992, 1482995, 1482996, 1482996};
    double error = 99.0;
    CHECK(compute(longUs, shortUs, 999991.22, 999991.06, error) == nullptr);
    CHECK(std::fabs(error + 0.34) < 0.02);      // medians: the short frame timed 4 us early does not count

    // Ideal frames: the sign, and the fixed delay of 700 us cancels.
    auto frames = [](double symbols, double ppm) { return std::vector<double>(PAIRS, symbols * 32768.0 * (1 + ppm / 1e6) + 700.0); };
    CHECK(compute(frames(260.25, 3), frames(45.25, 3), 1e6, 1e6, error) == nullptr && std::fabs(error + 3.0) < 0.01);    // slow: too low
    CHECK(compute(frames(260.25, -2), frames(45.25, -2), 1e6, 1e6, error) == nullptr && std::fabs(error - 2.0) < 0.01);

    // No result rather than a wrong one, and errorPpm is left alone.
    error = 99.0;
    std::vector<double> late = longUs; late[2] += 9;
    CHECK(compute(late, shortUs, 999991, 999991, error) != nullptr);
    CHECK(compute(longUs, shortUs, 999991, 999994, error) != nullptr);
    CHECK(compute(longUs, shortUs, 0, 999991, error) != nullptr);
    CHECK(compute({}, shortUs, 999991, 999991, error) != nullptr);
    CHECK(compute(frames(260.25, 80), frames(45.25, 80), 1e6, 1e6, error) != nullptr);
    CHECK(error == 99.0);

    // Offset = receiver - transmitter: F4MLV-10 heard by the calibrated T-Beam.
    CHECK(transmitterErrorHz(-0.4, 433775000.0, 580) == -754);

    if (failures == 0) std::printf("PASS: frequency calibration\n");
    return failures ? 1 : 0;
}
