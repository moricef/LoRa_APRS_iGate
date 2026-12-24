"""Check both P2 maps and the PlatformIO artifacts before a bench flash."""
import csv
from pathlib import Path
import struct
import unittest

HERE = Path(__file__).resolve().parent
BOARDS = {"ttgo-lora32-v21-ota-p2": "TGG2", "heltec_wifi_lora_32_V3_2-ota-p2": "HLV3",
          "QRPLabs_LightGateway_Plus_1_0-ota-p2": "QRLP"}
SUBTYPES = {"nvs": 2, "ota": 0, "ota_0": 16, "ota_1": 17, "spiffs": 0x82,
            "coredump": 3, "0x40": 0x40, "0x41": 0x41}


def layout(mib):
    with (HERE / "partitions" / f"ota_{mib}m.csv").open() as f:
        rows = csv.reader((s for s in f if not s.startswith("#")), skipinitialspace=True)
        return [(name, {"app": 0, "data": 1}[kind], SUBTYPES[sub], int(start, 0), int(size, 0))
                for name, kind, sub, start, size in rows]


class PartitionTests(unittest.TestCase):
    def test_geometry(self):
        for mib in (4, 8):
            pos = 0x9000
            parts = {}
            rows = layout(mib)
            for name, kind, sub, start, size in rows:
                self.assertNotIn(name, parts)
                self.assertEqual(start, pos, name)
                self.assertEqual(start % (4096 if kind else 65536), 0)
                self.assertGreater(size, 0)
                self.assertEqual(size % 4096, 0)
                parts[name] = (start, size)
                pos += size
            self.assertEqual(pos, mib << 20)
            self.assertEqual(parts["nvs"], (0x9000, 0x5000))
            self.assertEqual(parts["otadata"], (0xe000, 0x2000))
            limit = 0x1d0000 if mib == 4 else 0x1e0000
            self.assertEqual(parts["app0"], (0x10000, limit))
            self.assertEqual(parts["app1"], (0x10000 + limit, limit))
            if mib == 4:
                self.assertEqual(parts["spiffs"], (0x3e8000, 65536))
                self.assertEqual(parts["delta0"], (0x3b0000, 224*1024))
                self.assertNotIn("depot0", parts)
            else:
                self.assertEqual(parts["spiffs"], (0x3d0000, 131072))
                for i in range(2):
                    base = 0x400000 + i*0x200000
                    self.assertEqual(parts[f"depot{i}"], (base, limit))
                    self.assertEqual(parts[f"delta{i}"], (base + limit, 128*1024))

    def test_built_images(self):
        for env, board in BOARDS.items():
            path = HERE.parents[1] / ".pio" / "build" / env
            if not (path / "firmware.bin").exists():
                self.skipTest("build all three -p2 variants to check binaries")
            mib = 4 if board == "TGG2" else 8
            rows = layout(mib)
            table = (path / "partitions.bin").read_bytes()
            for i, (name, kind, sub, start, size) in enumerate(rows):
                record = struct.unpack_from("<HBBII16sI", table, i*32)
                self.assertEqual(record, (0x50aa, kind, sub, start, size, name.encode().ljust(16, b"\0"), 0))
            self.assertEqual(table[len(rows)*32:][:2], b"\xeb\xeb")
            app = (path / "firmware.bin").read_bytes()
            self.assertEqual(app[0], 0xe9)
            self.assertTrue(b"LORA-APRS-OTA-BOARD:" + board.encode() + b"\0" in app)
            self.assertLessEqual(len(app), rows[2][-1])


if __name__ == "__main__":
    unittest.main()
