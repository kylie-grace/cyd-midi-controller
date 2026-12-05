"""Test full persistent-safety wrappers against installed SDK API declarations.

Initialize Enter-Project.ps1 first. MSVC compile and host execution run through
the CYD storage-budget guard; no firmware/dependencies/device actions occur.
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
SDK = ROOT / "tools/arduino-data/packages/esp32/tools/esp32s3-libs/3.3.12/include"
BUDGET_RUNNER = ROOT / "src/esp32-platform/scripts/Run-CydBudget.py"


def main():
    if not COMPONENT.is_relative_to(ROOT):
        raise SystemExit("Component must remain on the approved development volume")
    budget = json.loads((ROOT / "audit/cyd-midi-storage-budget.json").read_text(encoding="utf-8-sig"))
    if shutil.disk_usage(ROOT).free < budget["minimum_free_bytes"]:
        raise SystemExit("CYD storage allowance exhausted; no host build started")
    source = COMPONENT / "persistent_safety.cpp"
    test = Path(__file__).parent / "persistent_safety/test.cpp"
    raw, test_raw = source.read_bytes(), test.read_bytes()
    assert b"CYD_SAFETY_HOST_TEST" in raw
    paths = {
        "partition": SDK / "esp_partition/include/esp_partition.h",
        "errors": SDK / "esp_common/include/esp_err.h",
        "store": SDK / "bt/host/nimble/nimble/nimble/host/include/host/ble_store.h",
        "host": SDK / "bt/host/nimble/nimble/nimble/host/include/host/ble_hs.h",
    }
    headers = {name: path.read_bytes() for name, path in paths.items()}
    texts = {name: data.decode() for name, data in headers.items()}
    declarations = [re.search(r"typedef int " + name + r"\([^;]*\);", texts["store"], re.S)[0]
                    for name in ("ble_store_read_fn", "ble_store_write_fn", "ble_store_delete_fn")]
    declarations.append(re.search(r"esp_err_t esp_partition_erase_range\([^;]*\);", texts["partition"], re.S)[0])
    for callback in ("read", "write", "delete"):
        assert re.search(r"ble_store_" + callback + r"_fn\s*\*store_" + callback + r"_cb\s*;", texts["host"])
    constants = {}
    for name in ("ESP_PARTITION_TYPE_DATA", "ESP_PARTITION_SUBTYPE_DATA_NVS", "ESP_PARTITION_SUBTYPE_DATA_NVS_KEYS"):
        constants[name] = re.search(r"\b" + name + r"\s*=\s*(0x[0-9a-fA-F]+|\d+)", texts["partition"])[1]
    for name, header in (("ESP_ERR_NOT_ALLOWED", "errors"), ("BLE_HS_ENOENT", "host"), ("BLE_HS_ENOTSUP", "host")):
        constants[name] = re.search(r"#define\s+" + name + r"\s+(0x[0-9a-fA-F]+|\d+)", texts[header])[1]
    assert re.search(r"typedef\s+int\s+esp_err_t\s*;", texts["errors"])
    abi = '#pragma once\n#include <cstddef>\n#include <cstdint>\nusing esp_err_t=int;\n'
    abi += 'struct esp_partition_t { uint8_t type=0,subtype=0; uint32_t address=0,size=0; };\n'
    abi += 'union ble_store_key { uint8_t bytes[32]; };\nunion ble_store_value { uint8_t bytes[48]; };\n'
    abi += 'extern "C" {\n' + '\n'.join(declarations) + '\n}\n'
    abi += '\n'.join('constexpr int ' + name + '=' + value + ';' for name, value in constants.items()) + '\n'
    abi += 'struct ble_hs_cfg { uint32_t before=0; ble_store_read_fn*store_read_cb=nullptr; ble_store_write_fn*store_write_cb=nullptr; ble_store_delete_fn*store_delete_cb=nullptr; uint32_t after=0; uint8_t other[16]={}; };\nextern struct ble_hs_cfg ble_hs_cfg;\n'
    audit = ROOT / "audit/host-tests" / (datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d-%H%M%S-%f") + "-cyd-persistent-safety")
    audit.mkdir(parents=True)
    (audit / "persistent_safety.cpp").write_bytes(raw)
    (audit / "test.cpp").write_bytes(test_raw)
    (audit / "sdk_abi.h").write_text(abi, encoding="utf-8")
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
    assert all(data == paths[name].read_bytes() for name, data in headers.items()), "SDK headers changed during test"
    count = re.search(r"groups=(\d+)", (audit / "run.log").read_text())
    assert count and int(count[1]) == 8
    sha = lambda data: hashlib.sha256(data).hexdigest()
    manifest = {"source": str(source), "source_sha256": sha(raw), "harness_sha256": sha(test_raw),
                "runner_sha256": sha(Path(__file__).read_bytes()), "compile_command": command, "passed_groups": int(count[1]),
                "sdk_headers": {name: {"path": str(paths[name]), "sha256": sha(data)} for name, data in headers.items()},
                "sdk_declarations": declarations, "sdk_constants": constants, "generated_abi_sha256": sha(abi.encode()),
                "method": "Full production wrapper copied byte-for-byte and included through CYD_SAFETY_HOST_TEST. Callback/erase declarations extracted unchanged from installed3.3.12 headers, checked with C++ type assertions.",
                "limitations": "Partition/store/config structures are host stand-ins, not SDK struct-layout or target-architecture ABI tests. No firmware linking, actual startup fallback, bond store, flash or radio operations qualified.",
                "budget_records": [str(audit / (name + ".log.storage.json")) for name in ("build", "run")]}
    (audit / "result.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print("PASS " + count[1] + " full-source persistent-safety groups: " + str(audit))


if __name__ == "__main__":
    main()
