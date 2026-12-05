"""Compile the complete unmodified return implementation with host stand-ins.

Dot-source Enter-Project.ps1 first. Both compilation and execution run through
Run-CydBudget.py. No SDK install, firmware build or device operation occurs.
"""
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(r"F:\ESP32Platform")
COMPONENT = Path(__file__).resolve().parents[1]
BUDGET_RUNNER = ROOT / "src/esp32-platform/scripts/Run-CydBudget.py"


def main():
    if not COMPONENT.is_relative_to(ROOT):
        raise SystemExit("Component must remain on the approved development volume")
    budget = json.loads((ROOT / "audit/cyd-midi-storage-budget.json").read_text(encoding="utf-8-sig"))
    if shutil.disk_usage(ROOT).free < budget["minimum_free_bytes"]:
        raise SystemExit("CYD storage allowance exhausted; no host build started")
    source = COMPONENT / "launcher_return.cpp"
    test = Path(__file__).parent / "launcher_return/test.cpp"
    raw, test_raw = source.read_bytes(), test.read_bytes()
    if b"CYD_RETURN_HOST_TEST" not in raw:
        raise SystemExit("Production host-test seam missing")
    audit = ROOT / "audit/host-tests" / (datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d-%H%M%S-%f") + "-cyd-launcher-return")
    audit.mkdir(parents=True)
    (audit / "launcher_return.cpp").write_bytes(raw)
    (audit / "test.cpp").write_bytes(test_raw)
    compiler = Path(r"C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Tools\MSVC\14.29.30133\bin\Hostx64\x64\cl.exe")
    vc = compiler.parents[3]
    sdk = Path(r"C:\Program Files (x86)\Windows Kits\10")
    version = "10.0.19041.0"
    env = os.environ.copy()
    env["INCLUDE"] = ";".join(str(p) for p in [vc / "include", *[sdk / "Include" / version / part for part in ("ucrt", "shared", "um", "winrt")]])
    env["LIB"] = ";".join(str(p) for p in [vc / "lib/x64", *[sdk / "Lib" / version / part / "x64" for part in ("ucrt", "um")]])
    command = [str(compiler), "/nologo", "/std:c++17", "/EHsc", "/W4", "/WX", "/utf-8", str(audit / "test.cpp"),
               "/Fo" + str(audit / "test.obj"), "/Fe" + str(audit / "test.exe"), "/Fd" + str(audit / "test.pdb"), "/link", "/INCREMENTAL:NO"]
    for name, args in (("build", command), ("run", [str(audit / "test.exe")])):
        budget_command = [sys.executable, str(BUDGET_RUNNER), "--cwd", str(audit), "--log", str(audit / (name + ".log")), "--", *args]
        result = subprocess.run(budget_command, cwd=audit, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (audit / (name + "-budget.log")).write_bytes(result.stdout)
        if result.returncode:
            print(result.stdout.decode(errors="replace"))
            raise SystemExit(name + " failed: " + str(audit / (name + ".log")))
    assert raw == source.read_bytes() and test_raw == test.read_bytes(), "Source changed during host tests"
    count = re.search(r"groups=(\d+)", (audit / "run.log").read_text())
    assert count and int(count[1]) == 25
    sha = lambda data: hashlib.sha256(data).hexdigest()
    manifest = {"source": str(source), "source_sha256": sha(raw), "harness_sha256": sha(test_raw),
                "runner_sha256": sha(Path(__file__).read_bytes()), "compile_command": command, "passed_groups": int(count[1]),
                "method": "Complete production launcher_return.cpp copied byte-for-byte and included through its existing CYD_RETURN_HOST_TEST seam; no function extraction or rewriting.",
                "limitations": "SDK partition/header/clock/USB/BLE/display stand-ins. Does not verify SDK struct ABI, physical flash, USB task teardown, timer wake or boot behavior.",
                "budget_records": [str(audit / (name + ".log.storage.json")) for name in ("build", "run")]}
    (audit / "result.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print("PASS " + count[1] + " actual-source return groups: " + str(audit))


if __name__ == "__main__":
    main()
