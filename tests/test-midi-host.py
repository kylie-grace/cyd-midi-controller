"""Explicit host-only test runner. Does not operate USB or build MCU firmware.

Run with python -B after Enter-Project.ps1. Uses existing MSVC read-only; all
objects/executables/logs stay in the F: audit tree and respect the task allowance.
"""
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

ROOT=Path(r"F:\ESP32Platform")
COMPONENT=Path(__file__).resolve().parents[1]


def main():
    budget=json.loads((ROOT/"audit/cyd-midi-storage-budget.json").read_text())
    assert shutil.disk_usage(ROOT).free>=budget["minimum_free_bytes"],"CYD storage allowance exhausted"
    sources=[COMPONENT/"midi_host.h",COMPONENT/"midi_host.cpp",COMPONENT/"tests/midi_host/host.h",COMPONENT/"tests/midi_host/test.cpp"]
    raw={str(path):path.read_bytes() for path in sources}
    stamp=datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d-%H%M%S-%f")
    audit=ROOT/"audit/host-tests"/(stamp+"-cyd-midi-host"); audit.mkdir(parents=True)
    stubs=audit/"stubs"; stubs.mkdir()
    for name in ["Arduino.h","esp_private/usb_phy.h","tusb.h"]:
        target=stubs/name; target.parent.mkdir(exist_ok=True)
        target.write_text('#include "host.h"\n')
    compiler=Path(r"C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Tools\MSVC\14.29.30133\bin\Hostx64\x64\cl.exe")
    vc=compiler.parents[3]; sdk=Path(r"C:\Program Files (x86)\Windows Kits\10"); version="10.0.19041.0"
    env=os.environ.copy()
    env["INCLUDE"]=";".join(str(p) for p in [vc/"include",*[sdk/"Include"/version/part for part in ("ucrt","shared","um","winrt")]])
    env["LIB"]=";".join(str(p) for p in [vc/"lib/x64",*[sdk/"Lib"/version/part/"x64" for part in ("ucrt","um")]])
    cmd=[str(compiler),"/nologo","/std:c++17","/EHsc","/W4","/WX","/utf-8","/DCYD_FREENOVE=1","/DARDUINO_USB_MODE=1",
        "/I"+str(stubs),"/I"+str(COMPONENT),"/I"+str(COMPONENT/"tests/midi_host"),str(COMPONENT/"tests/midi_host/test.cpp"),
        "/Fo"+str(audit/"test.obj"),"/Fe"+str(audit/"test.exe"),"/Fd"+str(audit/"test.pdb"),"/link","/INCREMENTAL:NO"]
    for label,command in [("build",cmd),("run",[str(audit/"test.exe")])]:
        with (audit/(label+".log")).open("wb") as log:
            result=subprocess.run(command,cwd=audit,env=env,stdout=log,stderr=subprocess.STDOUT)
        if result.returncode: raise SystemExit(label+" failed: "+str(audit/(label+".log")))
    for name,data in raw.items(): assert Path(name).read_bytes()==data,"Adapter changed during test"
    count=int(re.search(r"GROUPS_PASSED=(\d+)",(audit/"run.log").read_text()).group(1))
    result={"passed":True,"groups_passed":count,"msvc_flags":"/W4 /WX",
        "actual_adapter_sha256":{name:hashlib.sha256(data).hexdigest() for name,data in raw.items()},
        "hardware_tested":False,"limitations":"Actual framing/adapter, mocked SDK/PHY/FIFO/callbacks. TinyUSB descriptor parser, USB traffic and FM1 behavior not tested."}
    (audit/"result.json").write_text(json.dumps(result,indent=2)+"\n")
    print("PASS "+str(count)+" CYD USB MIDI host groups. Audit: "+str(audit))


if __name__=="__main__": main()
