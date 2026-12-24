#!/usr/bin/env python3
"""Build the in-app Download Play bundle from a user-supplied US Volume 1 image.

No ROM is downloaded. Uses only Python 3.11's standard library. The signed
bootstrap stays byte-for-byte intact; our guest is the unsigned second stage.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import sys
import tempfile
import zlib
from haxxstation_loader import LOADER
import station_codec

STATION_SIZE = 16_777_216
STATION_SHA1 = 'f18b55f3e1259c03e10d0ecb549693b42905ceb5'
BUILD = 0x00080c00
PROTOCOL = 3
LIMIT = 1400 * 1024
PROJECT = Path(__file__).resolve().parents[1]


def crc16(data):
    value = 0xffff
    for byte in data:
        value ^= byte
        for _ in range(8):
            value = (value >> 1) ^ (0xa001 if value & 1 else 0)
    return value


def u32(data, offset):
    return struct.unpack_from('<I', data, offset)[0]


def cpu_ranges(data):
    if len(data) < 512 or crc16(data[:0x15e]) != struct.unpack_from('<H', data, 0x15e)[0]:
        raise ValueError('Invalid DS header or header CRC.')
    result = []
    for label, offset in [('ARM9', 0x20), ('ARM7', 0x30)]:
        rom, entry, ram, size = struct.unpack_from('<IIII', data, offset)
        if not size or rom < 512 or rom + size > len(data):
            raise ValueError(f'{label}: executable range is outside the DS file.')
        if not ram <= (entry & ~1) < ram + size:
            raise ValueError(f'{label}: entry address is outside the loaded executable.')
        result.append((rom, entry, ram, size))
    return result


def nitro_files(data):
    """Parse bounded FNT/FAT tables; return paths and bytes, without extracting."""
    if len(data) < 512:
        raise ValueError('Station header is truncated.')
    fnt_at, fnt_size, fat_at, fat_size = struct.unpack_from('<IIII', data, 0x40)
    if (fnt_at < 512 or fnt_size < 8 or fnt_at + fnt_size > len(data)
            or fat_at < 512 or not fat_size or fat_size % 8 or fat_at + fat_size > len(data)):
        raise ValueError('Station filesystem tables are invalid.')
    fnt = data[fnt_at:fnt_at + fnt_size]
    count = struct.unpack_from('<H', fnt, 6)[0]
    if not 1 <= count <= min(4096, len(fnt) // 8):
        raise ValueError('Station directory count is invalid.')
    files, visited = {}, set()

    def walk(directory, prefix):
        index = directory - 0xf000
        if not 0 <= index < count or index in visited:
            raise ValueError('Invalid or cyclic station directory tree.')
        visited.add(index)
        position, file_id = struct.unpack_from('<IH', fnt, index * 8)
        if position < count * 8 or position >= len(fnt):
            raise ValueError('Station directory list is outside the FNT.')
        while position < len(fnt):
            marker = fnt[position]
            position += 1
            if marker == 0:
                return
            length = marker & 127
            if not length or position + length + (2 if marker & 128 else 0) > len(fnt):
                raise ValueError('Truncated station filename.')
            try:
                name = fnt[position:position + length].decode('ascii')
            except UnicodeDecodeError as error:
                raise ValueError('Non-ASCII station filename.') from error
            if '/' in name or '\\' in name or name in ('.', '..') or '\0' in name:
                raise ValueError('Unsafe station filename.')
            position += length
            path = prefix + name
            if marker & 128:
                child = struct.unpack_from('<H', fnt, position)[0]
                position += 2
                walk(child, path + '/')
            else:
                if file_id * 8 + 8 > fat_size:
                    raise ValueError('Station file ID is outside the FAT.')
                start, end = struct.unpack_from('<II', data, fat_at + file_id * 8)
                if start > end or end > len(data) or path in files:
                    raise ValueError('Station file range or duplicate path is invalid.')
                files[path] = data[start:end]
                file_id += 1
        raise ValueError('Unterminated station directory list.')

    walk(0xf000, '')
    return files


def signed_bootstrap(station):
    matches = [value for name, value in nitro_files(station).items()
               if name.rsplit('/', 1)[-1] == 'ds_demo_client.srl']
    if len(matches) != 1:
        raise ValueError('The station must contain one ds_demo_client.srl.')
    boot = matches[0]
    cpu_ranges(boot)
    signature = u32(boot, 0x80)
    if signature + 0x88 > len(boot) or boot[signature:signature + 4] != b'ac\x01\0':
        raise ValueError('The signed bootstrap trailer is missing.')
    return boot


def boot_records(data):
    return [i for i in range(len(data) - 31)
            if data[i:i + 8] == b'GPDSBT04' and u32(data, i + 12) == BUILD
            and data[i + 23] == PROTOCOL]


def raw_guest_payload(data):
    arm9, arm7 = cpu_ranges(data)
    if arm9[2] < 0x02000000 or arm9[2] + arm9[3] > 0x02332c40:
        raise ValueError('Guest ARM9 overlaps the HaxxStation loader working area.')
    if arm7[2] < 0x02380000 or arm7[2] + arm7[3] > 0x023e0000:
        raise ValueError('This prototype requires the project ARM7 staged at 0x02380000.')
    if any(u32(data, at) for at in (0x4c, 0x54, 0x5c)):
        raise ValueError('The guest must be filesystem-free and have no overlays.')
    banner = u32(data, 0x68)
    if banner < 512 or banner + 0x240 > len(data):
        raise ValueError('The guest banner/icon is missing.')
    icon = data[banner + 0x220:banner + 0x240] + data[banner + 0x20:banner + 0x220]
    aligned9, aligned7 = [(cpu[3] + 511) & ~511 for cpu in (arm9, arm7)]
    result = bytearray(512 + aligned9 + aligned7)
    result[:8] = b'HOMEBREW'
    result[0x0c:0x10] = b'####'
    result[0x14] = 0x0b
    struct.pack_into('<IIII', result, 0x20, 0x180, arm9[1], 0x02332c40, 0x100)
    struct.pack_into('<IIII', result, 0x30, 512 + aligned9, arm7[1], arm7[2], arm7[3])
    struct.pack_into('<II', result, 0x80, len(result), 512)
    result[0xc0:0x15e] = data[0xc0:0x15e]
    struct.pack_into('<H', result, 0x15e, crc16(result[:0x15e]))
    result[0x180:0x180 + len(LOADER)] = LOADER
    struct.pack_into('<IIII', result, 0x1bc, 512 + aligned9, 512, arm9[2], arm9[3])
    result[512:512 + arm9[3]] = data[arm9[0]:arm9[0] + arm9[3]]
    result[512 + aligned9:512 + aligned9 + arm7[3]] = data[arm7[0]:arm7[0] + arm7[3]]
    records = boot_records(result)
    if len(records) != 1:
        raise ValueError('Expected exactly one v0.4 guest startup record. Rebuild the guest.')
    at = records[0]
    if u32(result, at + 8) or u32(result, at + 24):
        raise ValueError('Use the original guest build, without a previous host binding.')
    return bytes(result), icon


def raw_station_menu(icon):
    """Encode the documented 0x52c station entry; pad to the client's 3 rows."""
    if len(icon) != 544:
        raise ValueError('Invalid station menu icon.')
    entry = bytearray(0x52c)
    entry[:0x200] = icon[32:]
    entry[0x200:0x220] = icon[:32]
    for offset, width, text in [
        (0x220, 128, 'Gartic Phone DS'),
        (0x2a0, 128, 'Drawing and guessing with friends'),
        (0x4a2, 32, 'Touch to draw and type'),
        (0x4c2, 32, 'Then reconnect to your host'),
        (0x522, 10, 'file.nds'),
    ]:
        encoded = text.encode('ascii')
        if len(encoded) >= width:
            raise ValueError('Station menu text exceeds its field.')
        entry[offset:offset + len(encoded)] = encoded
    entry[0x320] = 6  # Rating Pending: this homebrew has no ESRB rating.
    entry[0x321] = 0x15  # Touch guide.
    blank = bytearray(0x52c)
    blank[0x320:0x322] = b'\x06\x15'
    blank[0x522:0x52a] = b'file.nds'
    return struct.pack('<I', 3) + bytes(entry) + bytes(blank) * 2 + bytes(4)


def guest_payload(data):
    raw,icon=raw_guest_payload(data)
    at=boot_records(raw)[0]
    packed=station_codec.pack(raw,[(at,at+32)])
    restored,literals,matches=station_codec.unpack(packed,trace=True)
    if restored!=raw or len(boot_records(packed))!=1:
        raise ValueError('Compressed guest binding must remain unique and lossless.')
    if not any(start<=at and at+32<=start+(end-begin) for begin,end,start in literals):
        raise ValueError('Guest binding record must be entirely literal.')
    if any(a<at+32 and at<b or c<at+32 and at<d for a,b,c,d in matches):
        raise ValueError('Compressed matches must not depend on the guest binding.')
    return packed,icon


def station_menu(icon):
    return station_codec.pack(raw_station_menu(icon))


def make_bundle(bootstrap, menu, guest, icon):
    if len(icon) != 544 or len(menu) & 1 or len(guest) & 1:
        raise ValueError('Invalid Download Play asset length.')
    body = bootstrap + menu + guest + icon
    if len(body) + 64 > LIMIT:
        raise ValueError('The Download Play bundle exceeds the host memory limit.')
    header = bytearray(64)
    header[:8] = b'GPDPB001'
    struct.pack_into('<8I', header, 8, 1, BUILD, len(bootstrap), len(menu), len(guest),
                     len(icon), zlib.crc32(body), PROTOCOL)
    struct.pack_into('<I', header, 40, zlib.crc32(header[:40]))
    return bytes(header) + body


def write_new_atomic(path, data):
    """Publish in the same directory without replacing any existing file."""
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as fp:
            temporary = Path(fp.name)
            fp.write(data)
            fp.flush()
            os.fsync(fp.fileno())
        os.link(temporary, path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--station', type=Path, required=True,
                        help='Your matching US DS Download Station Volume 1 image')
    parser.add_argument('--guest', type=Path, default=PROJECT / 'release/GarticPhoneDS_Guest.nds')
    parser.add_argument('--bundle', type=Path, required=True, help='New downloadplay.bin output path')
    args = parser.parse_args()
    try:
        station, guest, output = [path.expanduser().resolve() for path in
                                  (args.station, args.guest, args.bundle)]
        manifest_path = output.with_name(output.name + '.json')
        if output.exists() or manifest_path.exists() or output in (station, guest):
            raise ValueError('Choose a new output path; existing files will not be overwritten.')
        if not station.is_file() or station.stat().st_size != STATION_SIZE:
            raise ValueError('Expected the 16,777,216-byte US Download Station Volume 1 image.')
        source = station.read_bytes()
        if hashlib.sha1(source).hexdigest() != STATION_SHA1:
            raise ValueError('The base image does not match the supported US Volume 1 SHA-1.')
        original_guest = guest.read_bytes()
        bootstrap = signed_bootstrap(source)
        payload, icon = guest_payload(original_guest)
        menu = station_menu(icon)
        bundle = make_bundle(bootstrap, menu, payload, icon)
        manifest = {'format': 'GPDPB001', 'build': BUILD, 'protocol': PROTOCOL,
                    'station_sha1': STATION_SHA1,
                    'guest_source_sha256': hashlib.sha256(original_guest).hexdigest(),
                    'bundle_sha256': hashlib.sha256(bundle).hexdigest(),
                    'lengths': {'bundle': len(bundle), 'bootstrap': len(bootstrap),
                                'menu': len(menu), 'guest': len(payload), 'icon': len(icon)}}
        write_new_atomic(output, bundle)
        try:
            write_new_atomic(manifest_path, (json.dumps(manifest, indent=2) + '\n').encode())
        except OSError:
            output.unlink()
            raise
        print(f'Created {output} ({len(bundle):,} bytes).')
        print('Embed it when building: make DOWNLOAD_BUNDLE="' + str(output) + '"')
        print('The sender is a hardware-test prototype; packaging does not verify stock-menu boot.')
    except (OSError, ValueError, struct.error, RecursionError) as error:
        print(f'Cannot prepare Download Play: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
