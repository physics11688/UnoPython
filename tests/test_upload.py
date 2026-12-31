"""PC upload protocol tests with a fake serial port."""
import contextlib
import io
import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import upload


class FakePort:
    def __init__(self, version="0.12", fail=False):
        self.version = version
        self.rx = bytearray()
        self.commands = []
        self.fail = fail
        self.paste = False

    @property
    def in_waiting(self):
        return min(23, len(self.rx))  # responses can be split at arbitrary boundaries

    def read(self, n):
        out = bytes(self.rx[:n])
        del self.rx[:n]
        return out

    def reset_input_buffer(self):
        self.rx.clear()

    def write(self, data):
        self.commands.append(data)
        if data == b"\x03":
            self.rx.extend(b"\r\nKeyboardInterrupt\r\n>>> ")
        elif data == b":help\n":
            self.rx.extend(f"UnoPython {self.version} | :paste\r\nSaved main.py runs at boot unless serial input is received during the 2 s startup window.\r\n>>> ".encode())
        elif data == b":paste\n":
            self.paste = True
            self.rx.extend(b"Paste Python source\r\n... ")
        elif self.paste and data.startswith((b":end", b":store")):
            self.paste = False
            status = b"ERROR" if self.fail else (b"STORED" if data.startswith(b":store") else b"OK")
            self.rx.extend(b"Printed >>> \n[OK]\n>>> \n" if self.version == "0.12" else b"Printed >>> \n")
            self.rx.extend(b"x" * 70000 + b"\n")
            self.rx.extend(b"[" + status + b"]\r\n")
            if self.version == "0.12":
                token = data.split()[1]
                self.rx.extend(b"[RESULT " + token + b" " + status + b"]\r\n")
            self.rx.extend(b">>> ")
        elif self.paste:
            self.rx.extend(b"... ")
        elif data == b":save\n":
            self.rx.extend(b"Saved main.py (plaintext in EEPROM)\r\n>>> ")
        return len(data)


class UploadTests(unittest.TestCase):
    def test_validation(self):
        self.assertEqual(upload.validate_source("\ufeffprint(1)\r\n"), [b"print(1)"])
        self.assertEqual(upload.validate_source("# hi\nprint(3)\r"), [b"# hi", b"print(3)"])
        for source in ("", "# comment", "print(1)\x03", "print(1)\x7f", "\tprint(1)", ":end", ":store abcdef01", "x"*192, "あ"*64, "x=1\n"*97, "#\n"*255+"x=1", ("x"*190+"\n")*11):
            with self.subTest(source=source[:20]), self.assertRaises(ValueError):
                upload.validate_source(source)

    def execute(self, port, **kwargs):
        stdout = io.TextIOWrapper(io.BytesIO(), encoding="utf-8")
        with contextlib.redirect_stdout(stdout):
            upload.transfer(port, [b"print(1)"], timeout=5, **kwargs)
        stdout.flush()
        data = stdout.buffer.getvalue()
        self.assertIn(b"x"*70000, data)

    def test_nonce_excludes_false_prompt_and_previous_success(self):
        port = FakePort()
        self.execute(port)
        self.assertRegex(port.commands[-1], rb"^:end [a-f0-9]{8}\n$")

    def test_store_save(self):
        port = FakePort()
        self.execute(port, store=True, save=True)
        self.assertRegex(port.commands[-2], rb"^:store [a-f0-9]{8}\n$")
        self.assertEqual(port.commands[-1], b":save\n")

    def test_actual_failure_even_after_fake_success(self):
        port = FakePort(fail=True)
        with self.assertRaisesRegex(RuntimeError, "reported an error"):
            self.execute(port, save=True)
        self.assertNotIn(b":save\n", port.commands)

    def test_unoos(self):
        class UnoOS:
            """The integrated firmware: shell first, then its Python mode."""
            def __init__(self, busy=0):
                self.rx, self.log, self.python, self.paste, self.busy = bytearray(), [], False, False, busy
            in_waiting = property(lambda self: len(self.rx))
            def reset_input_buffer(self): self.rx.clear()
            def read(self, n):
                out = bytes(self.rx[:n]); del self.rx[:n]; return out
            def write(self, data):
                self.log.append(data)
                if data == b"\x03" and self.busy:  # a running program, then its shell prompt
                    self.busy -= 1; reply = "\r\n[Python] 中断しました。\r\nroot@uno:/# "
                elif data == b"\x03": self.python = False; reply = "^C\r\n選択 > "
                elif data == b"python\n": self.python = True; reply = "python\r\nPythonモード\r\n>>> "
                elif data == b":help\n": reply = ":help\r\nUnoOS Python 1 | :paste :end :save :quit\r\n>>> "
                elif data == b":paste\n": self.paste = True; reply = "... "
                elif data == b":quit\n": reply = "[Python] 終了しました。\r\nroot@uno:/# "
                elif data.startswith((b":end ", b":save ")):
                    name, token = data.decode().split()
                    reply = f"[RESULT {token} {'OK' if name == ':end' else 'SAVED'}]\r\n>>> "
                else: assert self.paste; reply = "... "
                self.rx += reply.encode()
        def names(**options):
            port = UnoOS(options.pop("busy", 0))
            with contextlib.redirect_stdout(io.TextIOWrapper(io.BytesIO(), encoding="utf-8")):
                upload.transfer(port, [b"print(1)"], timeout=5, **options)
            return [x.split()[0] if x != b"\x03" else x for x in port.log]
        start = [b"\x03", b"python", b":help", b":paste", b"print(1)"]
        self.assertEqual(names(), start + [b":end", b":quit"])
        self.assertEqual(names(busy=2), [b"\x03"] * 2 + start + [b":end", b":quit"])
        self.assertEqual(names(save=True), start + [b":end", b":paste", b"print(1)", b":save", b":quit"])
        self.assertEqual(names(save=True, store=True), start + [b":save", b":quit"])
        with self.assertRaises(RuntimeError):
            names(store=True)

    def test_split_japanese_output(self):
        class Bytewise(FakePort):
            in_waiting = 1
        port, writes = Bytewise(), []
        port.rx.extend("温度 25度\n>>> ".encode())
        class Console:  # like Windows, decodes every write on its own
            buffer = property(lambda self: self)
            write = staticmethod(lambda data: writes.append(data.decode("utf-8")))
            flush = staticmethod(lambda: None)
        with contextlib.redirect_stdout(Console()):
            upload.wait_for(port, b">>> ", 5, True)
        self.assertEqual("".join(writes), "温度 25度\n>>> ")

    def test_auto_port(self):
        from types import SimpleNamespace as Port
        other = Port(device="COM1", vid=None, pid=None)
        uno = Port(device="COM12", vid=0x2341, pid=0x1002)
        self.assertEqual(upload.find_port(lambda: [other, uno]), "COM12")
        for ports in ([other], [uno, Port(device="COM13", vid=0x2341, pid=0x006D)]):
            with self.assertRaises(RuntimeError):
                upload.find_port(lambda: ports)

    def test_legacy(self):
        port = FakePort(version="0.11")
        self.execute(port)
        self.assertEqual(port.commands[-1], b":end\n")


if __name__ == "__main__":
    unittest.main()
