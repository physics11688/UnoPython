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


def check_toolchain_path(toolchain, platform=sys.platform):
    """Return why this directory cannot work, or None. Windows tools stop at 259 characters."""
    if platform == "win32" and len(str(toolchain)) + LONGEST_TOOLCHAIN_FILE > 259:
        return (f"フォルダのパスが長すぎてWindowsではビルドできません: {toolchain}\n"
                "C:\\UnoPython のような短い場所へ移すか、--toolchain C:\\uno-tools を指定してください。")
    return None


def failure_hints(paths, platform=sys.platform, machine="", rosetta=True, uploading=False):
    """Likely platform-specific causes, shown only after a build or upload failed."""
    if uploading:
        hints = ["シリアルモニタなど、ポートを使うアプリを閉じてから再実行してください。"]
        if platform.startswith("linux"):
            hints.append("permission denied の場合は、ユーザーを dialout グループに追加してください。")
        return hints
    hints = []
    if platform == "win32" and any(len(str(path)) > 40 for path in paths):
        hints.append("パスが長いと失敗することがあります。C:\\UnoPython のような短い場所で試してください。")
    if platform == "win32" and any(not str(path).isascii() for path in paths):
        hints.append("パスに日本語などが含まれています。C:\\UnoPython のような英数字だけの場所で試してください。")
    if platform == "darwin" and machine == "arm64" and not rosetta:
        hints.append("AppleシリコンのMacではRosettaが必要です: softwareupdate --install-rosetta")
    return hints
