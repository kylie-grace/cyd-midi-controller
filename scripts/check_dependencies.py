"""Verify the existing Bluetooth/USB Arduino SDK and exact source library pins."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", required=True, type=Path)
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[1]
    provenance = json.loads((project / "third_party/tinyusb/SDK_PROVENANCE.json").read_text())
    profile = json.loads((project / "freenove-build.json").read_text())
    for name, expected in provenance["files_sha256"].items():
        path = args.sdk / name
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != expected:
            raise SystemExit("Installed SDK differs from reviewed Bluetooth/USB ABI: " + name)
    for name, expected in profile["libraries"].items():
        path = project / ".pio/libdeps/freenove-fnk0104s" / name
        if not (path / ".git").is_dir():
            raise SystemExit("Pinned library source missing: " + name)
        head = subprocess.check_output(["git", "-C", str(path), "rev-parse", "HEAD"], text=True).strip()
        if head != expected or subprocess.call(["git", "-C", str(path), "diff", "--quiet", "HEAD"]):
            raise SystemExit("Pinned library source differs: " + name)
    print(json.dumps({"sdk": str(args.sdk), "files_sha256": provenance["files_sha256"],
                      "libraries": profile["libraries"], "verified": True}))


if __name__ == "__main__":
    main()
