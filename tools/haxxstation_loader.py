"""HaxxStation ARM9 loader bytes, from FIX94's MIT-licensed ndsfile.c.

Copyright (c) 2017 FIX94
Source revision: a8619f4cb4886b1a0f8cc012eb22d6c061652c26
Original HaxxStation work: Gericom, shutterbug2000 and Apache Thunder.
See docs/licenses/FIX94_WiiDSROMSender.txt for the full MIT license.
The four original executable fields are replaced by the package builder.
"""
LOADER = bytes.fromhex(
    '44 30 9f e5 2c 00 93 e5 2c 10 9f e5 01 00 40 e0 '
    '28 10 9f e5 01 00 80 e0 24 10 9f e5 24 20 9f e5 '
    '28 e0 9f e5 3e ff 2f e1 24 e0 9f e5 3e ff 2f e1 '
    '01 00 a0 e3 1c e0 9f e5 1e ff 2f e1 00 ae 11 00 '
    '00 40 00 00 00 00 00 02 20 6d 11 00 40 e8 3f 02 '
    '08 bb 32 02 24 af 32 02 78 3a 32 02'
)
