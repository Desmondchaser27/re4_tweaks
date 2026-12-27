#!/usr/bin/env python3
# Generates build.ninja driving real MSVC (cl.exe/link.exe) under Wine. Release|Win32.
import re, os
out = os.path.dirname(os.path.abspath(__file__))
src = os.environ.get("RE4_SRC") or os.path.dirname(os.path.dirname(out))  # RE4_SRC: build another checkout/worktree
def W(p): return "Z:" + p.replace("/", "\\")
proj = open(f"{src}/dllmain/dllmain.vcxproj", encoding="utf-8-sig").read()
files = sorted(set(os.path.normpath(f"{src}/dllmain/" + f.replace("\\", "/")) for f in re.findall(r'<ClCompile Include="([^"]+)"', proj)))
def fix(p):
    cur = "/"
    for part in p.split("/")[1:]:
        if os.path.exists(os.path.join(cur, part)): cur = os.path.join(cur, part); continue
        m = [x for x in os.listdir(cur) if x.lower() == part.lower()]
        cur = os.path.join(cur, m[0] if m else part)
    return cur
files = [fix(f) for f in files]
inc = "settings includes external external/freetype/include external/ModUtils external/injector/include external/simpleini external/imgui external/ImGuiFileDialog external/DirectXMath/Inc external/json/include external/spdlog/include".split()
incs = " ".join(f'/I"{W(src+"/"+i)}"' for i in inc) + f' /I"{W(out+"/gen")}"'
cflags = f'/nologo /c /MT /O2 /EHsc /std:c++17 /utf-8 /permissive /W0 /DNDEBUG /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX /D_WINDLL /DWIN32 /DUNICODE /D_UNICODE /Zc:wchar_t {incs}'
n = [f"cflags = {cflags}",
     f"rule cxx\n  command = {out}/cl.sh $cflags '$winin' /Fo$out\n  description = CL $in",
     f"rule rc\n  command = {out}/rc.sh $in $out\n  description = RC $in"]
objs = []
for i, f in enumerate(files):
    o = f"obj/{i}_{os.path.basename(f)}.obj"; objs.append(o)
    lang = "/TC" if f.endswith(".c") else ""
    n.append(f"build {o}: cxx {f}\n  winin = {W(f)}\n  cflags = $cflags {lang}")
n.append(f"build obj/dllmain.res: rc {src}/dllmain/dllmain.rc")
objs.append("obj/dllmain.res")
lp = f'/LIBPATH:"{W(src+"/external/freetype/lib/release_static")}"'
n.append(f"rule link\n  command = {out}/link.sh /nologo /DLL /MACHINE:X86 /SUBSYSTEM:WINDOWS /DEF:\"{W(src+'/Wrappers/x86.def')}\" /OUT:$out {lp} $in freetype.lib wininet.lib urlmon.lib\n  description = LINK $out")
n.append("build dinput8.dll: link " + " ".join(objs))
open(f"{out}/build.ninja", "w").write("\n".join(n) + "\n")
print(len(files), "sources")
