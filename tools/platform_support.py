"""What differs between Windows, macOS and Linux for the build and upload tools."""
import json
import os
from pathlib import Path
import shutil
import sys

ARDUINO_VID = 0x2341
R4_WIFI_PIDS = (0x1002, 0x006D)  # running sketch, bootloader
# Longest path below the toolchain directory on the include paths of core 1.6.0.
LONGEST_TOOLCHAIN_FILE = 162


def use_safe_output():
    """Japanese messages must not crash on a console with another code page."""
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(errors="replace")


def cli_candidates(platform=sys.platform, env=os.environ, home=None):
    """Arduino CLI copies that come with Arduino IDE 2."""
    home = home or Path.home()
    if platform == "win32":
        roots = [Path(env[name]) / tail for name, tail in
                 (("LOCALAPPDATA", "Programs/Arduino IDE"), ("ProgramFiles", "Arduino IDE")) if env.get(name)]
        resources, name = "resources/app", "arduino-cli.exe"
    elif platform == "darwin":
        roots = [Path("/Applications/Arduino IDE.app"), home / "Applications/Arduino IDE.app"]
        resources, name = "Contents/Resources/app", "arduino-cli"
    else:
        return []
    return [root / resources / folder / name for root in roots
            for folder in ("lib/backend/resources", "node_modules/arduino-ide-extension/build")]


def find_cli(platform=sys.platform, env=os.environ, home=None):
    found = shutil.which("arduino-cli", path=env.get("PATH"))
    if found:
        return found
    for path in cli_candidates(platform, env, home):
        if path.is_file():
            return str(path)
    return None


def boards_from_cli(output):
    """Port names of connected UNO R4 WiFi boards in `arduino-cli board list --json`."""
    data = json.loads(output)
    detected = data.get("detected_ports") or [] if isinstance(data, dict) else data
    ports = []
    for item in detected:
        port = item.get("port") or {}
        usb = port.get("properties") or {}
        ids = []
        for key in ("vid", "pid"):
            try:
                ids.append(int(usb.get(key, ""), 16))
            except ValueError:
                ids.append(-1)
        known = any(board.get("fqbn") == "arduino:renesas_uno:unor4wifi" for board in item.get("matching_boards") or [])
        if port.get("protocol", "serial") == "serial" and (known or (ids[0] == ARDUINO_VID and ids[1] in R4_WIFI_PIDS)):
            ports.append(port["address"])
    return ports


def only_board(ports):
    """The single connected board, or an explanation of what to do."""
    if len(ports) == 1:
        return ports[0]
    if not ports:
        raise RuntimeError("UNO R4 WiFiが見つかりません。USBケーブル（データ通信対応）を確認するか、--helpを見てポート名を直接指定してください。")
    raise RuntimeError("ボードが複数あります。ポート名を指定してください: " + ", ".join(ports))


def needs_short_path(path):
    """The Windows compiler fails beyond 259 characters and on many non-ASCII paths."""
    return not str(path).isascii() or len(str(path)) + LONGEST_TOOLCHAIN_FILE > 259


class WindowsDrives:
    """The calls behind the `subst` command. Letters last until logout or remove()."""
    def __init__(self):
        import ctypes
        self.ctypes = ctypes
        self.kernel = ctypes.WinDLL("kernel32", use_last_error=True)

    def target(self, letter):
        """What a letter stands for; an empty string if it is free."""
        text = self.ctypes.create_unicode_buffer(32768)
        return text.value if self.kernel.QueryDosDeviceW(letter + ":", text, len(text)) else ""

    def add(self, letter, folder):
        if not self.kernel.DefineDosDeviceW(0, letter + ":", folder):
            raise RuntimeError(f"ドライブ {letter}: を割り当てられません（エラー {self.ctypes.get_last_error()}）")

    def remove(self, letter, folder):
        self.kernel.DefineDosDeviceW(6, letter + ":", folder)  # only this exact definition


class ShortPaths:
    """Let the build work in any folder, such as a home folder with a Japanese name.

    On Windows, folders the compiler cannot handle get a temporary drive letter.
    Elsewhere, and for ordinary Windows folders, paths stay as they are.
    """
    def __init__(self, platform=sys.platform, drives=None):
        self.active = platform == "win32"
        self.drives = drives
        self.mapped = []  # (folder, letter, ours)

    def __call__(self, path):
        if not self.active or not needs_short_path(path):
            return path
        for folder, letter, _ in self.mapped:
            if path.is_relative_to(folder):
                short = type(path)(letter + ":\\") / path.relative_to(folder)
                if not needs_short_path(short):
                    return short
        self.drives = self.drives or WindowsDrives()
        folder = str(path)
        # Windows notes \\??\\C:\\folder, or \\??\\UNC\\server\\share for a network folder.
        known = "\\??\\" + ("UNC" + folder[1:] if folder.startswith("\\\\") else folder)
        letters = {letter: self.drives.target(letter) for letter in "UVWXYZTSRQPONMLKJIHG"}
        # A build that was killed, or one still running, may have left it assigned.
        letter = next((k for k, v in letters.items() if v.lower() == known.lower()), None)
        ours = letter is None
        if ours:
            letter = next((k for k, v in letters.items() if not v), None)
            if letter is None:
                raise RuntimeError("空いているドライブ文字がありません。C:\\UnoPython のような短い場所で実行してください。")
            self.drives.add(letter, folder)
            print(f"{letter}: = {folder}（ビルド中だけ使う短い名前）", flush=True)
        self.mapped.append((path, letter, ours))
        return type(path)(letter + ":\\")

    def close(self):
        while self.mapped:
            folder, letter, ours = self.mapped.pop()
            if ours:
                self.drives.remove(letter, str(folder))


def failure_hints(platform=sys.platform, machine="", rosetta=True, uploading=False):
    """Likely platform-specific causes, shown only after a build or upload failed."""
    if uploading:
        hints = ["シリアルモニタなど、ポートを使うアプリを閉じてから再実行してください。"]
        if platform.startswith("linux"):
            hints.append("permission denied の場合は、ユーザーを dialout グループに追加してください。")
        return hints
    hints = []
    if platform == "darwin" and machine == "arm64" and not rosetta:
        hints.append("AppleシリコンのMacではRosettaが必要です: softwareupdate --install-rosetta")
    return hints
