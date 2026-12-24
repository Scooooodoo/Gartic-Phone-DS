#!/usr/bin/env python3
"""Structural audit of the resource-free host and guest homebrew ROMs."""
from pathlib import Path
import hashlib
import json
import struct

root = Path(__file__).resolve().parents[1]
resource = root / 'build/download_resource.bin'
meta = json.loads((root / 'build/download_resource.json').read_text())
assert resource.is_file() and resource.stat().st_size == 0
assert meta['embedded'] is False and meta['lengths']['bundle'] == 0
roms = sorted((root / 'release').glob('*.nds'))
assert len(roms) == 2
for rom in roms:
    b = rom.read_bytes()
    assert len(b) >= 512
    for off in (0x20, 0x30):
        start, entry, ram, size = struct.unpack_from('<IIII', b, off)
        assert start >= 512 and size and start + size <= len(b)
        assert ram <= (entry & ~1) < ram + size
    print(hashlib.sha256(b).hexdigest(), rom.name, len(b))
print('PASS resource-free build metadata and ARM9/ARM7 ROM ranges')
