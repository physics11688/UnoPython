"""Windows, macOS and Linux differences, checked on any of them."""
import json
import os
from pathlib import Path, PurePosixPath, PureWindowsPath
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

    class Drives:
        def __init__(self, used):
            self.used = dict(used)

        def target(self, letter):
            return self.used.get(letter, "")

        def add(self, letter, folder):
            assert letter not in self.used
            self.used[letter] = "\\??\\" + folder

        def remove(self, letter, folder):
            assert self.used.pop(letter) == "\\??\\" + folder

    def test_any_home_folder_on_windows(self):
        W = PureWindowsPath
        drives = self.Drives({"U": "\\Device\\Harddisk1"})
        short = host.ShortPaths("win32", drives)
        plain = W(r"C:\Users\taro\Documents\UnoPython\build\arduino-toolchain")
        self.assertEqual(short(plain), plain)
        self.assertEqual(len(drives.used), 1)
        home = W("C:\\Users\\山田\\UnoPython")
        self.assertEqual(short(home), W("V:\\"))
        self.assertEqual(short(home / "build/firmware/combined"), W("V:/build/firmware/combined"))
        deep = W("C:\\Users\\" + "a" * 100 + "\\UnoPython")
        self.assertEqual(short(deep), W("W:\\"))
        # A second build at the same time shares the letter and leaves it alone.
        other = host.ShortPaths("win32", drives)
        self.assertEqual(other(home), W("V:\\"))
        other.close()
        self.assertEqual(set(drives.used), {"U", "V", "W"})
        short.close()
        self.assertEqual(set(drives.used), {"U"})

    def test_no_free_letter(self):
        full = self.Drives({letter: "x" for letter in "GHIJKLMNOPQRSTUVWXYZ"})
        with self.assertRaises(RuntimeError):
            host.ShortPaths("win32", full)(PureWindowsPath("C:\\山田"))

    def test_other_systems_keep_paths(self):
        home = PurePosixPath("/Users/山田/" + "a" * 300)
        self.assertEqual(host.ShortPaths("darwin")(home), home)

    @unittest.skipUnless(sys.platform == "win32", "Windows drive letters")
    def test_real_drive_letter(self):
        with tempfile.TemporaryDirectory() as folder:
            home = Path(folder).resolve() / "山田 太郎"
            home.mkdir()
            short = host.ShortPaths()
            drive = short(home)
            try:
                self.assertEqual(len(str(drive)), 3)
                self.assertTrue(short.drives.target(str(drive)[0]).endswith(str(home)))
                if not os.environ.get("WINE_WITHOUT_SUBST"):
                    (drive / "a.txt").write_text("x")
                    self.assertTrue((home / "a.txt").is_file())
            finally:
                short.close()
            self.assertEqual(short.drives.target(str(drive)[0]), "")

    def test_hints(self):
        self.assertIn("Rosetta", "".join(host.failure_hints("darwin", "arm64", False)))
        self.assertIn("閉じて", "".join(host.failure_hints("darwin", "arm64", False, True)))
        self.assertNotIn("Rosetta", "".join(host.failure_hints("darwin", "arm64", True)))


if __name__ == "__main__":
    host.use_safe_output()  # as the tools do; a Windows console may lack Japanese
    unittest.main()
