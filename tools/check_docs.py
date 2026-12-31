"""Run tested Markdown snippets using a compiled tests/doc_runner.cpp executable."""
import argparse
import json
import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BLOCK = re.compile(r"<!-- doc-test: (\{[^\n]+\}) -->\n```python\n(.*?)```", re.DOTALL)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runner", type=Path)
    args = parser.parse_args()
    count = 0
    names = set()
    for file in sorted((ROOT / "docs").glob("*.md")):
        text = file.read_text(encoding="utf-8")
        snippets = list(BLOCK.finditer(text))
        if text.count("<!-- doc-test:") != len(snippets):
            raise SystemExit(f"{file.name}: invalid doc-test marker")
        for match in snippets:
            info = json.loads(match[1])
            name = info["name"]
            if name in names:
                raise SystemExit(f"Duplicate test: {name}")
            names.add(name)
            command = [str(args.runner.resolve())] + (["web"] if info.get("web") else [])
            result = subprocess.run(command, input=match[2], capture_output=True, text=True, timeout=10)
            if result.returncode or result.stdout != info["output"]:
                raise SystemExit(f"{file.name}: {name} failed\nExpected {info['output']!r}\nActual {result.stdout!r}\n{result.stderr}")
            count += 1
    if count == 0:
        raise SystemExit("No documentation snippets found")
    print(f"{count} documentation examples passed on mock hardware")


if __name__ == "__main__":
    main()
