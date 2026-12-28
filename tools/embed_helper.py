"""Keep the widget's readable Python source in sync with the standalone helper."""
import argparse
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
START = '  let bridgePy = """\n'
END = '\n"""'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    widget = ROOT / "omalauncher/omatime.owl"
    text = widget.read_text(encoding="utf-8")
    start = text.index(START) + len(START)
    end = text.index(END, start)
    license_lines = (ROOT / "LICENSE").read_text(encoding="utf-8").splitlines()
    notice = "\n".join("# " + line if line else "#" for line in license_lines)
    helper = (ROOT / "bridge/omatime.py").read_text(encoding="utf-8")
    # Owl uses triple double quotes as the literal's delimiters.
    helper = helper.split("\n", 1)[1].rstrip("\n").replace('"""', "'''")
    updated = text[:start] + notice + "\n\n" + helper + text[end:]
    if args.check:
        if updated != text:
            parser.error("run python3 tools/embed_helper.py to sync the embedded source")
    else:
        widget.write_text(updated, encoding="utf-8")


if __name__ == "__main__":
    main()
