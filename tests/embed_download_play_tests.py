"""Verify stale-guest rejection and reproducible host-only resource packaging."""
from pathlib import Path
import hashlib
import json
import struct
import subprocess
import sys
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import embed_download_play as embed
import prepare_download_play as dp
from prepare_download_play_tests import synthetic_boot


class Embedding(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.native = (ROOT / 'release/GarticPhoneDS_Guest.nds').read_bytes()
        cls.guest, cls.icon = dp.guest_payload(cls.native)
        cls.bundle = dp.make_bundle(synthetic_boot(), dp.station_menu(cls.icon), cls.guest, cls.icon)

    def test_rejects_damage_stale_guest_and_wrong_station(self):
        lengths = embed.validate_bundle(self.bundle, self.native)
        self.assertEqual(lengths['guest'], len(self.guest))
        corrupt = bytearray(self.bundle)
        corrupt[-1] ^= 1
        with self.assertRaisesRegex(ValueError, 'CRC'):
            embed.validate_bundle(corrupt, self.native)
        stale = bytearray(self.guest)
        stale[600] ^= 1
        bad = dp.make_bundle(synthetic_boot(), dp.station_menu(self.icon), stale, self.icon)
        with self.assertRaisesRegex(ValueError, 'different guest'):
            embed.validate_bundle(bad, self.native)
        with self.assertRaisesRegex(ValueError, 'SHA-1'):
            embed.from_station(bytes(dp.STATION_SIZE), self.native)

    def test_resource_generation_incremental_and_mode_switch(self):
        with tempfile.TemporaryDirectory(prefix='download resource ') as directory:
            temp = Path(directory)
            bundle = temp / 'prepared.bin'
            bundle.write_bytes(self.bundle)
            output = temp / 'host.s'
            command = [sys.executable, str(ROOT / 'tools/embed_download_play.py'),
                       '--guest', str(ROOT / 'release/GarticPhoneDS_Guest.nds'), '--output', str(output)]
            def run(*extra, success=True):
                result = subprocess.run(command + list(extra), capture_output=True, text=True)
                self.assertEqual(result.returncode == 0, success, result.stderr)
                return result
            run('--bundle', str(bundle))
            self.assertEqual(output.with_suffix('.bin').read_bytes(), self.bundle)
            self.assertIn('.incbin', output.read_text())
            before = [p.stat().st_mtime_ns for p in (output, output.with_suffix('.bin'))]
            run('--bundle', str(bundle))
            self.assertEqual(before, [p.stat().st_mtime_ns for p in (output, output.with_suffix('.bin'))])
            manifest = json.loads(output.with_suffix('.json').read_text())
            self.assertEqual(manifest['guest_source_sha256'], hashlib.sha256(self.native).hexdigest())
            previous_assembly = output.read_bytes()
            boot = bytearray(synthetic_boot())
            boot[550] ^= 1
            changed_bundle = dp.make_bundle(bytes(boot), dp.station_menu(self.icon), self.guest, self.icon)
            self.assertEqual(len(changed_bundle), len(self.bundle))
            bundle.write_bytes(changed_bundle)
            run('--bundle', str(bundle))
            self.assertNotEqual(output.read_bytes(), previous_assembly)  # Reassemble even at the same size.
            self.assertEqual(output.with_suffix('.bin').read_bytes(), changed_bundle)
            run('--station', str(bundle), '--bundle', str(bundle), success=False)
            self.assertEqual(output.with_suffix('.bin').read_bytes(), changed_bundle)
            run()
            self.assertEqual(output.with_suffix('.bin').read_bytes(), b'')
            self.assertIn('.word 0', output.read_text())
            self.assertNotIn('.incbin', output.read_text())
            result = subprocess.run(command[:-1] + [str(bundle.with_suffix('.s')), '--bundle', str(bundle)],
                                    capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(bundle.read_bytes(), changed_bundle)


if __name__ == '__main__':
    unittest.main(verbosity=2)
