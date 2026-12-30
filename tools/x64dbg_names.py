#!/usr/bin/env python3
"""names.py: gives x64dbg the names of all functions bound in main (labels other agents set at other addresses stay). Run after each merge."""
import json, pathlib, re, subprocess
P = pathlib.Path('/mnt/1TB/x64dbg/out/shared/Xmen-444ddaa60ee7.names.json')
src = subprocess.run(['git', 'grep', '-hE', r'0x[0-9a-fA-F]{6,8}, *"', 'main', '--', 'src'], capture_output=True, text=True, check=True).stdout
ours = {}
for m in re.finditer(r'0x([0-9a-fA-F]{6,8}), *"([^"]+)"', src):
    if 0x401000 <= (a := int(m[1], 16)) < 0x7b0000 and not re.fullmatch('[0-9a-f]+', m[2]): ours.setdefault('0x%X' % (a - 0x400000), m[2])
data = json.loads(P.read_text()) if P.exists() else {}
kept = [l for l in data.get('labels', []) if not (l['module'] == 'xmen.exe' and l['address'] in ours)]
data['labels'] = kept + [{'module': 'xmen.exe', 'manual': True, 'address': a, 'text': t} for a, t in ours.items()]
P.write_text(json.dumps(data, indent=1)); print(len(ours), 'names of ours,', len(kept), 'of others')
