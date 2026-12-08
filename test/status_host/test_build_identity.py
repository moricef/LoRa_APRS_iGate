"""Check that web and radio diagnostics share one generated build time."""
import datetime
import gzip
import os
from pathlib import Path
import runpy
import tempfile
import unittest
from unittest import mock


REPO = Path(__file__).resolve().parents[2]


class BuildIdentityTests(unittest.TestCase):
    def test_build_timestamp_is_generated_once_and_shared(self):
        class BuildEnvironment(dict):
            def GetProjectOption(self, name, default):
                return ['-DRFOTA_LABEL=\\"OTA2.3\\"'] if name == "build_flags" else default

            def subst(self, value):
                self.assert_variable = value
                return "build"

            def Append(self, **kwargs):
                self.update(kwargs)

        class Clock(datetime.datetime):
            calls = 0

            @classmethod
            def utcnow(cls):
                cls.calls += 1
                return cls(2026, 12, 8, 10, 20, cls.calls)

        env = BuildEnvironment(BOARD="ttgo-lora32-v21")
        with tempfile.TemporaryDirectory() as folder:
            previous = os.getcwd()
            try:
                os.chdir(folder)
                Path("src").mkdir()
                Path("data_embed").mkdir()
                Path("src/LoRa_APRS_iGate.cpp").write_text(
                    'String versionNumber = "4.0.2RXT";\nString versionDate = "2026-09-29";\n'
                )
                for name in (REPO / "data_embed").iterdir():
                    if name.name.endswith(".gz") or not name.is_file():
                        continue
                    Path("data_embed", name.name).write_bytes(b"%BUILD_INFO%")
                with mock.patch("datetime.datetime", Clock):
                    result = runpy.run_path(str(REPO / "tools/compress.py"), init_globals={
                        "env": env, "Import": lambda name: None,
                    })
                header = Path("build/generated/firmware_build.h").read_text()
                page = gzip.decompress(Path("data_embed/index.html.gz").read_bytes()).decode()
                self.assertEqual(Clock.calls, 1)
                self.assertEqual(result["current_date"], "2026-12-08 10:20:01 UTC")
                self.assertIn('FIRMWARE_BUILD_UTC "2026-12-08 10:20:01 UTC"', header)
                self.assertIn("Build date: 2026-12-08 10:20:01 UTC", page)
                self.assertIn("Firmware: 4.0.2RXT-OTA2.3", page)
                self.assertIn("build/generated", env["CPPPATH"])
                source = (REPO / "src/query_utils.cpp").read_text()
                branch = source.split('queryQuestion == "?APRSV"', 1)[1].split('queryQuestion == "?APRSP"', 1)[0]
                self.assertIn("answer.concat(FIRMWARE_BUILD_UTC)", branch)
                self.assertNotIn("answer.concat(versionDate)", branch)
            finally:
                os.chdir(previous)


if __name__ == "__main__":
    unittest.main()
