"""Require the reviewed TinyUSB host ABI from the already-installed pinned SDK."""
import hashlib
import json
from pathlib import Path
Import("env")

project = Path(env.subst("$PROJECT_DIR"))
provenance = json.loads((project / "third_party/tinyusb/SDK_PROVENANCE.json").read_text())
sdk = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32-libs"))
for name, expected in (
    (provenance["midi_host_header"], provenance["midi_host_header_sha256"]),
    (provenance["archive"], provenance["archive_sha256"]),
):
    path = sdk / name
    if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise RuntimeError("TinyUSB SDK source/ABI differs from the reviewed host driver: " + name)
