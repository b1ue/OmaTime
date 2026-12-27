"""Collect the matching Emery installer and Omalauncher files for a release."""
import argparse
import json
from pathlib import Path
from shutil import copyfile
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pbw", nargs="?", type=Path, help="installer from pebble build")
    args = parser.parse_args()
    manifest = json.loads((ROOT / "package.json").read_text(encoding="utf-8"))
    version = manifest["version"]
    if args.pbw is None:
        installers = list((ROOT / "build").glob("*.pbw"))
        if len(installers) != 1:
            parser.error("run pebble build or pass the path to the installer")
        args.pbw = installers[0]
    with ZipFile(args.pbw) as installer:
        built = json.loads(installer.read("appinfo.json"))
        if (built["versionLabel"], built["uuid"]) != (version, manifest["pebble"]["uuid"]):
            parser.error("installer version or UUID differs from package.json; rebuild first")
        if "emery/pebble-app.bin" not in installer.namelist():
            parser.error("installer is missing the Emery watch application")

    helper = ROOT / "bridge/omatime.py"
    if helper.read_bytes() != (ROOT / "omatime.py").read_bytes():
        parser.error("update the standalone helper from bridge/omatime.py before packaging")
    widget = ROOT / "omalauncher/omatime.owl"
    if f'version: "{version}"' not in widget.read_text(encoding="utf-8"):
        parser.error("update the widget version from package.json before packaging")

    output = ROOT / "build/release"
    output.mkdir(parents=True, exist_ok=True)
    files = {
        f"OmaTime-{version}.pbw": args.pbw,
        "omatime.py": helper,
        "omatime.owl": widget,
    }
    for name, source in files.items():
        copyfile(source, output / name)
    with ZipFile(output / f"OmaTime-{version}-bundle.zip", "w", ZIP_DEFLATED) as bundle:
        for name, source in files.items():
            bundle.write(source, name)
        bundle.write(ROOT / "omalauncher/README.md", "README.md")
        bundle.write(ROOT / "LICENSE", "LICENSE")
    print(output)


if __name__ == "__main__":
    main()
