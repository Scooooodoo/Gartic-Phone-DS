# Public release verification — v0.8.24

Built with saved BlocksDS 1.24.0 and Wonderful GCC 16.2.0 packages on Linux.
Both ARM9/ARM7 builds succeeded. Portable tests use ASan/UBSan, and the
retained tests covering all nine modes, 2–8 players, maliciously malformed
packets, loss/duplicates, mixed rooms, rejoin, chat, drawings, exports,
UI, avatar editor, radio transitions and power work passed. All 719
screen pairs in the layout audit passed (390 host, 329 guest).
The UI and source were changed where private artwork or golden fixtures
were removed; the original-art tests replace commercial-asset tests.
The initially failing compilation and private-fixture references were
corrected; the affected targets were rerun successfully. Test output is
aggregated across these runs in [test-results.txt](test-results.txt).

Additional local-only full payload reconstruction using the user's recovered
startup and the newly built public guest passed all 16 scenarios. Included
[transfer-model.csv](transfer-model.csv) contains timing and packet counts
only, not the private payload. Clean seven-peer model window: 72.726 s;
all-loss seven-peer model: 103.998 s; late-receiver model: 109.322 s.
These deterministic protocol model windows omit real hardware setup,
user selection delays and RF differences. They are **not** download times
measured on consoles.

Both release ROMs are resource-free. The generated resource file has zero
bytes. Inspected both for the complete recovered signed startup and its
signature; neither was found. The new screenshots come from the desktop
renderer and are not screenshots of commercial software. A standard audit
is repeatable using tools/check_public_release.py. No private startup,
bundle, console firmware, BIOS or original retail graphics/audio is included.

## Release ROMs

| Binary | Bytes | SHA-256 |
| --- | ---: | --- |
| GarticPhoneDS.nds | 373248 | 9488925bfa98fff578b285d70b91637df069aaa2a3856e881431689d52946ccd |
| GarticPhoneDS_Guest.nds | 247808 | af3042ba756f04b526e97d0d96d7a6047fd5a45bab34b762468567d797a2c5ed |

No new physical or native emulator walkthrough was performed. Real
RF/firmware compatibility, battery power and hardware memory high-water
mark remain to be measured. The GNU linker emits a GNU-stack note for
existing toolchain objects; build succeeds.
