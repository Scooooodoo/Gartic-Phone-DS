#!/usr/bin/env python3
"""Set the internal title while retaining the ROM's homebrew identifiers."""
from pathlib import Path
import struct,sys
from prepare_download_play import crc16
from embed_download_play import write_if_changed
path=Path(sys.argv[1]);data=bytearray(path.read_bytes())
if len(data)<0x200:raise ValueError('Truncated NDS image')
identity=bytes(data[12:18]);data[:12]=b'GARTIC PHONE'
struct.pack_into('<H',data,0x15e,crc16(data[:0x15e]))
assert bytes(data[12:18])==identity
write_if_changed(path,bytes(data))
