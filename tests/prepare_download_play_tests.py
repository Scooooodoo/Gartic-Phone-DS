"""Synthetic parser fixtures never authenticate as Nintendo-signed software."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import prepare_download_play as dp
import station_codec


def synthetic_boot():
    data = bytearray(2440)
    struct.pack_into('<IIII', data, 0x20, 512, 0x02000010, 0x02000000, 981)
    struct.pack_into('<IIII', data, 0x30, 1536, 0x02380010, 0x02380000, 491)
    struct.pack_into('<I', data, 0x80, 2304)
    data[2304:2308] = b'ac\x01\0'
    struct.pack_into('<H', data, 0x15e, dp.crc16(data[:0x15e]))
    return bytes(data)


def synthetic_station():
    boot = synthetic_boot()
    root_names = b'\x82mb\x01\xf0\0'
    file_name = b'ds_demo_client.srl'
    child_names = bytes([len(file_name)]) + file_name + b'\0'
    fnt = struct.pack('<IHH', 16, 0, 2)
    fnt += struct.pack('<IHH', 16 + len(root_names), 0, 0xf000)
    fnt += root_names + child_names
    fat_at, boot_at = 512 + len(fnt), 1024
    data = bytearray(boot_at + len(boot))
    struct.pack_into('<IIII', data, 0x40, 512, len(fnt), fat_at, 8)
    data[512:512 + len(fnt)] = fnt
    struct.pack_into('<II', data, fat_at, boot_at, len(data))
    data[boot_at:] = boot
    return data


class Preparation(unittest.TestCase):
    def test_station_tree_and_bootstrap_preservation(self):
        station = synthetic_station()
        self.assertEqual(dp.nitro_files(station), {'mb/ds_demo_client.srl': synthetic_boot()})
        self.assertEqual(dp.signed_bootstrap(station), synthetic_boot())
        corruptions = []
        for at, value in [(0x40, 0xfffffff0), (0x44, 4), (0x4c, 7), (512, 8)]:
            bad = bytearray(station)
            struct.pack_into('<I', bad, at, value)
            corruptions.append(bad)
        bad = bytearray(station)
        bad[16 + 512 + 3:16 + 512 + 5] = b'\0\xf0'
        corruptions.append(bad)
        bad = bytearray(station)
        fat = dp.u32(bad, 0x48)
        struct.pack_into('<I', bad, fat + 4, len(bad) + 1)
        corruptions.append(bad)
        for bad in corruptions:
            with self.assertRaises(ValueError):
                dp.nitro_files(bad)

    def test_native_guest_repacking_and_menu(self):
        source = (ROOT / 'release/GarticPhoneDS_Guest.nds').read_bytes()
        packed, icon = dp.guest_payload(source)
        guest = station_codec.unpack(packed)
        original9, original7 = dp.cpu_ranges(source)
        arm9, arm7 = dp.u32(guest, 0x1c0), dp.u32(guest, 0x30)
        self.assertEqual(guest[arm9:arm9 + original9[3]], source[original9[0]:original9[0] + original9[3]])
        self.assertEqual(guest[arm7:arm7 + original7[3]], source[original7[0]:original7[0] + original7[3]])
        self.assertEqual(dp.u32(guest, 0x1bc), arm7)
        self.assertEqual(dp.u32(guest, 0x1c4), original9[2])
        self.assertEqual(dp.crc16(guest[:0x15e]), struct.unpack_from('<H', guest, 0x15e)[0])
        self.assertEqual(len(dp.boot_records(guest)), 1)
        self.assertEqual(len(icon), 544)
        packed_menu = dp.station_menu(icon)
        menu = station_codec.unpack(packed_menu)
        self.assertEqual(len(menu), 3980)
        self.assertEqual(dp.u32(menu, 0), 3)
        for row in range(3):
            self.assertEqual(menu[4 + row * 0x52c + 0x522:4 + row * 0x52c + 0x52a], b'file.nds')
        damaged = bytearray(source)
        damaged[0x15e] ^= 1
        with self.assertRaises(ValueError):
            dp.guest_payload(damaged)
        bundle = dp.make_bundle(synthetic_boot(), packed_menu, packed, icon)
        self.assertEqual(dp.u32(bundle, 40), zlib.crc32(bundle[:40]))
        self.assertEqual(dp.u32(bundle, 32), zlib.crc32(bundle[64:]))
        (ROOT / 'build').mkdir(exist_ok=True)
        (ROOT / 'build/download_play_test_fixture.bin').write_bytes(bundle)

    def test_refuses_overwrite_and_unsigned_station(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / 'bundle.bin'
            dp.write_new_atomic(path, b'original')
            with self.assertRaises(FileExistsError):
                dp.write_new_atomic(path, b'replacement')
            self.assertEqual(path.read_bytes(), b'original')
            station = Path(temp) / 'wrong.nds'
            station.write_bytes(bytes(dp.STATION_SIZE))
            result = subprocess.run(
                [sys.executable, str(ROOT / 'tools/prepare_download_play.py'),
                 '--station', str(station), '--bundle', str(Path(temp) / 'new.bin')],
                capture_output=True, text=True, check=False)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('SHA-1', result.stderr)
            self.assertFalse((Path(temp) / 'new.bin').exists())
        with self.assertRaises(ValueError):
            dp.make_bundle(synthetic_boot(), bytes(17), bytes(512), bytes(544))
        with self.assertRaises(ValueError):
            dp.make_bundle(synthetic_boot(), bytes(16), bytes(dp.LIMIT), bytes(544))


if __name__ == '__main__':
    unittest.main(verbosity=2)
