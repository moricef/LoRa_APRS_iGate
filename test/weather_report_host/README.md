# Weather report format

Run `make -C test/weather_report_host test` from the repository root.

Beacons use a compressed position, whose `csT` bytes already carry the wind.
The `.../...` DIR/SPD extension belongs to the uncompressed format and is not
repeated (APRS 1.2 draft c, chapter 12). The test also checks temperatures
from -01 to -09 °F, 100 % humidity (`00`) and missing or out-of-range values,
sent as dots.
