#!/usr/bin/env python3
"""Generate a host-only ARM9 resource for a single-file Download Play ROM.

Inputs are private build files. Nothing is fetched or read from SD at runtime.
The guest must already be built; it never contains this resource itself.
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
import prepare_download_play as dp


def split_bundle(data):
    if not 64 <= len(data) <= dp.LIMIT or data[:8] != b'GPDPB001':
        raise ValueError('Invalid prepared Download Play bundle length or magic.')
    version, build, boot, menu, guest, icon, checksum, protocol = struct.unpack_from('<8I', data, 8)
    if (version != 1 or build != dp.BUILD or protocol != dp.PROTOCOL
            or dp.u32(data, 40) != zlib.crc32(data[:40])
            or checksum != zlib.crc32(data[64:])
            or 64 + boot + menu + guest + icon != len(data)
            or boot < 512 or menu < 16 or menu & 1 or guest < 512 or guest & 1 or icon != 544):
        raise ValueError('Prepared bundle header, lengths, build or CRC is invalid.')
    at = 64
    parts = []
    for size in (boot, menu, guest, icon):
        parts.append(data[at:at + size])
        at += size
    bootstrap = parts[0]
    dp.cpu_ranges(bootstrap)
    signature = dp.u32(bootstrap, 0x80)
    if signature + 0x88 > len(bootstrap) or bootstrap[signature:signature + 4] != b'ac\x01\0':
        raise ValueError('Prepared bundle has no signed bootstrap trailer.')
    return parts


def validate_bundle(data, native_guest):
    bootstrap, menu, guest, icon = split_bundle(data)
    expected_guest, expected_icon = dp.guest_payload(native_guest)
    if guest != expected_guest:
        raise ValueError('Prepared bundle contains a different guest. Rebuild with DOWNLOAD_STATION.')
    if icon != expected_icon or menu != dp.station_menu(expected_icon):
        raise ValueError('Prepared bundle menu/icon does not match the current guest.')
    if data != dp.make_bundle(bootstrap, menu, guest, icon):
        raise ValueError('Prepared bundle is not in the canonical format.')
    return dict(bundle=len(data), bootstrap=len(bootstrap), menu=len(menu), guest=len(guest), icon=len(icon))


def from_station(source, native_guest):
    if len(source) != dp.STATION_SIZE or hashlib.sha1(source).hexdigest() != dp.STATION_SHA1:
        raise ValueError('Expected the matching 16,777,216-byte US Volume 1 image and SHA-1.')
    payload, icon = dp.guest_payload(native_guest)
    return dp.make_bundle(dp.signed_bootstrap(source), dp.station_menu(icon), payload, icon)


def write_if_changed(path, data):
    """Atomic replacement of generated build outputs, retaining identical mtimes."""
    if path.is_file() and path.read_bytes() == data:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as fp:
            temporary = Path(fp.name)
            fp.write(data)
            fp.flush()
            os.fsync(fp.fileno())
        os.replace(temporary, path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)
    return True


def assembly(resource, size, digest):
    filename = str(resource)
    if '\n' in filename or '\r' in filename:
        raise ValueError('Generated resource path must not contain a newline.')
    include = '.incbin ' + json.dumps(filename, ensure_ascii=False) if size else '.byte 0'
    return ('// Generated host-only resource. Do not link into the guest.\n'
            '// Bundle SHA-256: ' + digest + '\n'
            '.section .rodata.gp_download_bundle,"a",%progbits\n'
            '.balign 4\n'
            '.global gp_download_bundle\n'
            '.type gp_download_bundle,%object\n'
            'gp_download_bundle:\n' + include + '\n'
            '.size gp_download_bundle,.-gp_download_bundle\n'
            '.balign 4\n'
            '.global gp_download_bundle_size\n'
            '.type gp_download_bundle_size,%object\n'
            'gp_download_bundle_size:\n.word ' + str(size) + '\n'
            '.size gp_download_bundle_size,4\n'
            '.section .note.GNU-stack,"",%progbits\n').encode()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--guest', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True, help='Generated assembly in the build directory')
    parser.add_argument('--station', default='', help='Private source image, or empty for an unbundled build')
    parser.add_argument('--bundle', default='', help='Prepared bundle matching this exact guest')
    args = parser.parse_args()
    try:
        if args.station and args.bundle:
            raise ValueError('Set only one of DOWNLOAD_STATION and DOWNLOAD_BUNDLE.')
        output = args.output.expanduser().resolve()
        resource = output.with_suffix('.bin')
        manifest_path = output.with_suffix('.json')
        guest_path = args.guest.expanduser().resolve()
        input_path = Path(args.station or args.bundle).expanduser().resolve() if args.station or args.bundle else None
        if len({output, resource, manifest_path}) != 3 or any(
                path in (guest_path, input_path) for path in (output, resource, manifest_path)):
            raise ValueError('Generated outputs must not overwrite input files.')
        native_guest = guest_path.read_bytes()
        dp.guest_payload(native_guest)  # Also validate the guest in Local Play-only builds.
        data = b''
        if args.station:
            data = from_station(input_path.read_bytes(), native_guest)
        elif args.bundle:
            data = input_path.read_bytes()
        lengths = validate_bundle(data, native_guest) if data else {'bundle': 0}
        manifest = {'format': 'GPDPB001', 'build': dp.BUILD, 'protocol': dp.PROTOCOL,
                    'embedded': bool(data), 'lengths': lengths,
                    'guest_source_sha256': hashlib.sha256(native_guest).hexdigest(),
                    'bundle_sha256': hashlib.sha256(data).hexdigest() if data else None,
                    'station_sha1': dp.STATION_SHA1 if args.station else None}
        source = assembly(resource, len(data), hashlib.sha256(data).hexdigest())
        changed = write_if_changed(resource, data)
        changed |= write_if_changed(manifest_path, (json.dumps(manifest, indent=2) + '\n').encode())
        changed |= write_if_changed(output, source)
        print(f'Host Download Play resource: {len(data):,} bytes; ' + ('updated.' if changed else 'unchanged.'))
    except (OSError, ValueError, struct.error, RecursionError) as error:
        print(f'Cannot embed Download Play: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
