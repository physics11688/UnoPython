"""Windows, macOS and Linux differences, checked on any of them."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import platform_support as host


class PlatformTests(unittest.TestCase):
    def test_find_cli_bundled_with_the_ide(self):
        with tempfile.TemporaryDirectory() as folder:
            home = Path(folder)
            env = {"PATH": "", "LOCALAPPDATA": str(home / "Local")}
            for platform, name in (("win32", "Local/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"),
                                   ("darwin", "Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli")):
                path = home / name
                self.assertNotEqual(host.find_cli(platform, env, home), str(path))
                path.parent.mkdir(parents=True)
                path.touch()
                self.assertIn(path, host.cli_candidates(platform, env, home))
                if not any(p.is_file() for p in host.cli_candidates(platform, env, home)[:2] if home not in p.parents):
                    self.assertEqual(host.find_cli(platform, env, home), str(path))
            self.assertIsNone(host.find_cli("linux", {"PATH": ""}, home))

    def test_path_has_priority(self):
        with tempfile.TemporaryDirectory() as folder:
            cli = Path(folder) / ("arduino-cli.exe" if os.name == "nt" else "arduino-cli")
            cli.touch()
            cli.chmod(0o755)
            self.assertEqual(Path(host.find_cli(env={"PATH": folder})), cli)

    def test_board_list(self):
        def port(address, vid="", pid="", fqbn=None, protocol="serial"):
            item = {"port": {"address": address, "protocol": protocol, "properties": {"vid": vid, "pid": pid}}}
            return dict(item, matching_boards=[{"fqbn": fqbn}]) if fqbn else item
        uno = port("COM7", "0x2341", "0x1002", "arduino:renesas_uno:unor4wifi")
        others = [port("COM1"), port("COM3", "0x2341", "0x0043", "arduino:avr:uno"),
                  port("192.168.1.5", protocol="network", fqbn="arduino:renesas_uno:unor4wifi")]
        self.assertEqual(host.boards_from_cli(json.dumps({"detected_ports": others + [uno]})), ["COM7"])
        self.assertEqual(host.boards_from_cli(json.dumps([port("/dev/cu.usbmodem1", "0x2341", "0x006D")])), ["/dev/cu.usbmodem1"])
        self.assertEqual(host.boards_from_cli(json.dumps({"detected_ports": [], "warnings": ["x"]})), [])
        self.assertEqual(host.boards_from_cli(json.dumps({"detected_ports": None})), [])

    def test_only_board(self):
        self.assertEqual(host.only_board(["COM7"]), "COM7")
        for ports in ([], ["COM7", "COM8"]):
            with self.assertRaises(RuntimeError):
                host.only_board(ports)

    def test_windows_path_limit(self):
        self.assertIsNone(host.check_toolchain_path(r"C:\UnoPython\build\arduino-toolchain", "win32"))
        self.assertIn("長すぎ", host.check_toolchain_path("C:\\" + "a" * 100, "win32"))
        self.assertIsNone(host.check_toolchain_path("/" + "a" * 200, "darwin"))

    def test_hints(self):
        text = "".join(host.failure_hints([r"C:\Users\山田\UnoPython"], "win32"))
        self.assertIn("日本語", text)
        self.assertIn("Rosetta", "".join(host.failure_hints(["/x"], "darwin", "arm64", False)))
        self.assertIn("閉じて", "".join(host.failure_hints(["/x"], "darwin", "arm64", False, True)))
        self.assertNotIn("Rosetta", "".join(host.failure_hints(["/x"], "darwin", "arm64", True)))


if __name__ == "__main__":
    unittest.main()
