#include "weather_report.h"
#include <cstdlib>
#include <iostream>

static void same(const std::string& got, const std::string& want) {
    if (got != want) { std::cerr << "got " << got << ", want " << want << '\n'; std::exit(1); }
}

int main() {
    using namespace WeatherReport;
    same(temperature(77.4f), "077");
    same(temperature(-5.2f), "-05");
    same(temperature(-12.0f), "-12");
    same(temperature(104.0f), "104");
    same(temperature(-120.0f), "...");
    same(temperature(NAN), "...");
    same(humidity(50.9f), "50");
    same(humidity(7.0f), "07");
    same(humidity(100.0f), "00");
    same(humidity(0.0f), "01");
    same(humidity(120.0f), "..");
    same(pressure(1013.25f), "10132");
    same(pressure(990.0f), "09900");
    same(pressure(0.0f), ".....");
    same(noData(), "g...t...");
    same(data(temperature(77), humidity(50), pressure(990)), "g...t077h50b09900");
    std::cout << "PASS: weather report\n";
}
