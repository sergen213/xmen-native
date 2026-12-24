#!/usr/bin/env python3
"""Writes the method tables of the probe from the mingw headers: interfaces.py <include folder> > interfaces.inc"""
import pathlib
import re
import sys

WANTED = {
    "d3d9.h": ["IDirect3D9", "IDirect3DDevice9", "IDirect3DTexture9", "IDirect3DCubeTexture9", "IDirect3DVolumeTexture9",
               "IDirect3DSurface9", "IDirect3DVertexBuffer9", "IDirect3DIndexBuffer9", "IDirect3DQuery9",
               "IDirect3DStateBlock9", "IDirect3DSwapChain9"],
    "dinput.h": ["IDirectInput8A", "IDirectInputDevice8A"],
    "dsound.h": ["IDirectSound8", "IDirectSoundBuffer8", "IDirectSound3DBuffer", "IDirectSound3DListener",
                 "IDirectSoundNotify"],
}
include = pathlib.Path(sys.argv[1])
slot = 0
names, kinds = [], []
for header, interfaces in WANTED.items():
    text = (include / header).read_text(errors="replace")
    for interface in interfaces:
        body = re.search(rf"DECLARE_INTERFACE\w*\(\s*{interface}\s*[,)].*?\n\}};", text, re.S)
        if not body:
            sys.exit(f"{interface} is not in {header}")
        methods = re.findall(r"STDMETHOD(?:_\([^,]+,\s*|\()\s*(\w+)\s*\)\s*\(\s*(THIS_?)([^;]*)\)\s*PURE", body[0])
        short = interface.replace("IDirect3D", "").replace("IDirect", "").removesuffix("9") or "D3D"
        kinds.append((short, slot, len(methods)))
        for name, this, arguments in methods:
            count = 1 + (arguments.count(",") + 1 if this == "THIS_" else 0)
            names.append(f'    {{"{short}.{name}", {count}}},')
            slot += 1
print("struct Method { const char* name; int arguments; };")
print(f"constexpr int METHODS = {slot};")
print("static const Method METHOD[METHODS] = {", *names, "};", sep="\n")
for short, first, count in kinds:
    print(f"constexpr int {short}_FIRST = {first}, {short}_COUNT = {count};")
