"""Validate lossless station packing and generate independent C++ decoder cases."""
from pathlib import Path
import random,struct,sys,unittest
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
import station_codec as c
import prepare_download_play as dp
class Codec(unittest.TestCase):
    def test_round_trips_and_token_boundaries(self):
        rng=random.Random(7821)
        cases=[bytes([x%256 for x in range(n)]) for n in [1,2,3,4,18,19,238,239,273,274,512,4096]]
        cases += [b'A'*n for n in [1,3,34,288,20000]]
        cases += [rng.randbytes(10000),bytes(range(256))*200]
        prefix=rng.randbytes(18000);cases += [prefix+prefix[:15000],prefix+rng.randbytes(16000)+prefix[:12000]]
        fixture=bytearray();
        for raw in cases:
            packed=c.pack(raw);self.assertEqual(c.unpack(packed),raw)
            fixture.extend(struct.pack('<II',len(raw),len(packed))+raw+packed)
        (ROOT/'build/station-codec-fixtures.bin').write_bytes(fixture)
    def test_binding_is_literal_and_has_no_dependents(self):
        native=(ROOT/'release/GarticPhoneDS_Guest.nds').read_bytes();raw,_=dp.raw_guest_payload(native);packed,_=dp.guest_payload(native)
        at=dp.boot_records(raw)[0];wire_at=dp.boot_records(packed)[0]
        restored,literals,matches=c.unpack(packed,True);self.assertEqual(restored,raw)
        self.assertTrue(any(start<=at and at+32<=start+end-begin for begin,end,start in literals))
        self.assertFalse(any(a<at+32 and at<b or d<at+32 and at<e for a,b,d,e in matches))
        rng=random.Random(159)
        for _ in range(32):
            record=rng.randbytes(32);changed=bytearray(packed);changed[wire_at:wire_at+32]=record
            expected=bytearray(raw);expected[at:at+32]=record
            self.assertEqual(c.unpack(bytes(changed)),bytes(expected))
        (ROOT/'build/v089-raw-guest.bin').write_bytes(raw)
        (ROOT/'build/v089-packed-guest.bin').write_bytes(packed)
        menu=dp.station_menu(dp.guest_payload(native)[1]);self.assertEqual(c.unpack(menu),dp.raw_station_menu(dp.guest_payload(native)[1]))
    def test_invalid_container_and_stream_are_rejected(self):
        valid=c.pack(b'A'*5000)
        for n in [0,7,15,16,len(valid)-2]:
            with self.assertRaises(ValueError):c.unpack(valid[:n])
        for at,value in [(0,0),(8,255),(12,255),(len(valid)-3,2)]:
            p=bytearray(valid);p[at]=value
            with self.assertRaises(ValueError):c.unpack(bytes(p))
        with self.assertRaises(ValueError):c.pack(b'')
        with self.assertRaises(ValueError):c.pack(b'abc',[(0,4)])
if __name__=='__main__':unittest.main(verbosity=2)
