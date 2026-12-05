"""Build actual menu rendering/dispatch with host stand-ins, on F: only."""
import datetime, hashlib, json, os
from pathlib import Path
import re, subprocess, sys
ROOT=Path(r"F:\ESP32Platform")
COMPONENT=Path(__file__).resolve().parents[1]
def function(source,name):
    start=re.search(r"(?:void|bool) "+name+r"\([^;{}]*\)\s*\{",source).start()
    brace=source.index("{",start);depth=0
    for token in re.finditer(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|[{}]',source[brace:],re.S):
        if token.group()=="{":depth+=1
        elif token.group()=="}":
            depth-=1
            if depth==0:return source[start:brace+token.end()]
    raise ValueError("Unterminated menu function")
def main():
    stamp=datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d-%H%M%S-%f")
    audit=ROOT/"audit/host-tests"/(stamp+"-cyd-menu");audit.mkdir(parents=True)
    paths=[COMPONENT/"CYD-MIDI-Controller.ino",COMPONENT/"ui_elements.h",COMPONENT/"menu_layout.h",COMPONENT/"board_port.h",Path(__file__).with_name("menu_test.cpp")]
    raw={p:p.read_bytes() for p in paths}
    ino=raw[paths[0]].decode().replace("\r\n","\n");ui=raw[paths[1]].decode().replace("\r\n","\n")
    generated="\n\n".join([function(ui,"isButtonPressed"),function(ino,"drawMenu"),function(ino,"handleMenuTouch")])+"\n"
    (audit/"production-menu.h").write_text(generated)
    (audit/"test.cpp").write_bytes(raw[paths[-1]])
    compiler=Path(r"C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Tools\MSVC\14.29.30133\bin\Hostx64\x64\cl.exe")
    vc=compiler.parents[3];sdk=Path(r"C:\Program Files (x86)\Windows Kits\10");version="10.0.19041.0"
    env=os.environ.copy()
    env["INCLUDE"]=";".join(str(p) for p in [vc/"include",*[sdk/"Include"/version/p for p in ("ucrt","shared","um","winrt")]])
    env["LIB"]=";".join(str(p) for p in [vc/"lib/x64",*[sdk/"Lib"/version/p/"x64" for p in ("ucrt","um")]])
    for variant,defines in [("freenove",["/DCYD_FREENOVE=1","/DCYD_MENU_HOST_TEST=1"]),("original",[])]:
        cmd=[str(compiler),"/nologo","/std:c++17","/EHsc","/W4","/WX","/utf-8",*defines,"/I"+str(COMPONENT),str(audit/"test.cpp"),"/Fo"+str(audit/(variant+".obj")),"/Fe"+str(audit/(variant+".exe")),"/Fd"+str(audit/(variant+".pdb")),"/link","/INCREMENTAL:NO"]
        for name,command in [(variant+"-build",cmd),(variant+"-run",[str(audit/(variant+".exe"))])]:
            wrapped=[sys.executable,str(ROOT/"src/esp32-platform/scripts/Run-CydBudget.py"),"--cwd",str(audit),"--log",str(audit/(name+".log")),"--",*command]
            result=subprocess.run(wrapped,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            (audit/(name+"-budget.log")).write_bytes(result.stdout)
            if result.returncode:raise SystemExit("Menu check failed; inspect "+str(audit/(name+".log")))
    assert all(p.read_bytes()==b for p,b in raw.items())
    record={"source_sha256":{p.name:hashlib.sha256(b).hexdigest() for p,b in raw.items()},"variants_passed":["Freenove","original CYD"],"freenove_physical_pixels_checked":153600,"method":"Exact production menu drawing, hit dispatch and legacy button helper; shared production geometry and physical-to-logical transform; display/mode/return stand-ins","limits":"No physical panel/font rasterization, touch controller, USB/BLE or timer-wake qualification"}
    (audit/"result.json").write_text(json.dumps(record,indent=2)+"\n")
    print("PASS menu rendering/dispatch checks: "+str(audit))
if __name__=="__main__":main()
