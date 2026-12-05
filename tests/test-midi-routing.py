"""Compile exact production USB/BLE routing and panic functions with host mocks.

Run through coordinating Run-CydBudget.py after Enter-Project.ps1. No MCU build,
real BLE/USB traffic, dependency install or device access is performed.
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


def function(source,name):
    start=source.index("void "+name+"(")
    brace=source.index("{",start); depth=0
    for token in re.finditer(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[{}]',source[brace:],re.S):
        if token.group()=="{": depth+=1
        elif token.group()=="}":
            depth-=1
            if not depth: return source[start:brace+token.end()]
    raise AssertionError("Unterminated function "+name)


def class_body(source,name):
    start=source.index("class "+name+":")
    brace=source.index("{",start); depth=0
    for token in re.finditer(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[{}]',source[brace:],re.S):
        if token.group()=="{": depth+=1
        elif token.group()=="}":
            depth-=1
            if not depth: return source[start:brace+token.end()]+";"
    raise AssertionError("Unterminated class "+name)


def main():
    budget=json.loads((ROOT/"audit/cyd-midi-storage-budget.json").read_text(encoding="utf-8-sig"))
    assert shutil.disk_usage(ROOT).free>=budget["minimum_free_bytes"],"CYD storage allowance exhausted"
    ino=COMPONENT/"CYD-MIDI-Controller.ino"; utils=COMPONENT/"midi_utils.h"; packet=COMPONENT/"midi_host.h"
    raw={str(path):path.read_bytes() for path in [ino,utils,packet]}
    sources={name:data.decode().replace("\r\n","\n") for name,data in raw.items()}
    functions={"cydSendBleMidi":function(sources[str(ino)],"cydSendBleMidi"),
               "sendMIDI":function(sources[str(utils)],"sendMIDI"),
               "stopAllModes":function(sources[str(utils)],"stopAllModes"),
               "MIDICallbacks":class_body(sources[str(ino)],"MIDICallbacks"),
               "MIDICharacteristicCallbacks":class_body(sources[str(ino)],"MIDICharacteristicCallbacks")}
    stamp=datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d-%H%M%S-%f")
    audit=ROOT/"audit/host-tests"/(stamp+"-cyd-midi-routing"); audit.mkdir(parents=True)
    generated="\n\n".join(functions.values())+"\n"
    (audit/"production-routing.h").write_text(generated,encoding="utf-8")
    test=Path(__file__).with_name("midi_routing_test.cpp").read_bytes(); (audit/"test.cpp").write_bytes(test)
    sha=lambda data:hashlib.sha256(data).hexdigest()
    manifest={"source_sha256":{name:sha(data) for name,data in raw.items()},
              "exact_function_sha256":{name:sha(body.encode()) for name,body in functions.items()},
              "test_sha256":sha(test),"runner_sha256":sha(Path(__file__).read_bytes()),
              "warning_exception":"C4244 suppressed around exact production functions: original int panic-loop index is bounded0..127 before byte argument conversion.",
              "limitations":"Exact routing/panic/BLE helper/subscription/server callback classes with real portable USB frame helper; mocked USB FIFO/callback timing, NimBLE mbuf/GATT, BLE wrapper and time. No SDK queues, radio, USB descriptors, musical-mode output or pedal behavior proof."}
    (audit/"source-manifest.json").write_text(json.dumps(manifest,indent=2)+"\n")
    compiler=Path(r"C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Tools\MSVC\14.29.30133\bin\Hostx64\x64\cl.exe")
    vc=compiler.parents[3]; sdk=Path(r"C:\Program Files (x86)\Windows Kits\10"); version="10.0.19041.0"
    env=os.environ.copy()
    env["INCLUDE"]=";".join(str(p) for p in [vc/"include",*[sdk/"Include"/version/part for part in ("ucrt","shared","um","winrt")]])
    env["LIB"]=";".join(str(p) for p in [vc/"lib/x64",*[sdk/"Lib"/version/part/"x64" for part in ("ucrt","um")]])
    cmd=[str(compiler),"/nologo","/std:c++17","/EHsc","/W4","/WX","/utf-8","/DCYD_FREENOVE=1",
         "/I"+str(COMPONENT),str(audit/"test.cpp"),"/Fo"+str(audit/"test.obj"),"/Fe"+str(audit/"test.exe"),
         "/Fd"+str(audit/"test.pdb"),"/link","/INCREMENTAL:NO"]
    for label,command in [("build",cmd),("run",[str(audit/"test.exe")])]:
        with (audit/(label+".log")).open("wb") as log:
            result=subprocess.run(command,cwd=audit,env=env,stdout=log,stderr=subprocess.STDOUT)
        if result.returncode: raise SystemExit(label+" failed: "+str(audit/(label+".log")))
    for name,data in raw.items(): assert Path(name).read_bytes()==data,"Production source changed during test"
    count=int(re.search(r"GROUPS_PASSED=(\d+)",(audit/"run.log").read_text()).group(1))
    (audit/"result.json").write_text(json.dumps({"passed":True,"groups_passed":count,"msvc_flags":"/W4 /WX",
        "warning_exception":manifest["warning_exception"],
        "hardware_tested":False,"limitations":manifest["limitations"]},indent=2)+"\n")
    print("PASS "+str(count)+" exact production MIDI routing/panic groups. Audit: "+str(audit))


if __name__=="__main__": main()
