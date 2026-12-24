# Credits and third-party notices

Project code: Gartic Phone DS contributors (including Scooooodoo).
MIT license applies to the original project source and documentation, not
to third-party material. The reusable SDK descends from the same project.

| Component | Provenance and license |
| --- | --- |
| Modified DSWiFi | BlocksDS revision 02f193979c945b41386f5b5050f7cc426a999484; see vendor/dswifi/COPYING, COPYING.lwip, COPYING.mbedtls, GPDS_CHANGES.md and individual source headers |
| libnds and ARM7 services | BlocksDS project; libnds distribution license and Zlib ARM7 notice under docs/licenses |
| HaxxStation loader | FIX94's MIT-licensed WiiDSROMSender revision a8619f4cb4886b1a0f8cc012eb22d6c061652c26; credit Gericom, shutterbug2000 and Apache Thunder; see docs/licenses/FIX94_WiiDSROMSender.txt |
| Toolchain | BlocksDS/Wonderful, GCC/libstdc++ runtime, picolibc, ndstool; version lock in docs/toolchain-lock.json; linked runtime/startup notices in docs/licenses |

Upstream: https://codeberg.org/blocksds/sdk,
https://codeberg.org/blocksds/dswifi,
https://github.com/FIX94/WiiDSROMSender,
https://gcc.gnu.org/, https://github.com/picolibc/picolibc.

No retail Nintendo program, signed station image, BIOS or bootable firmware
is distributed. Nintendo and associated names are trademarks of their
respective owners; use of compatibility terminology does not imply endorsement.

- DejaVu Sans and DejaVu Sans Bold: included under assets/fonts/ with their
  Bitstream Vera/DejaVu license; font tables are generated from those fonts.
- Original project icons and chat illustrations: source SVG masters in assets/ui.
  Launcher banner is original homebrew artwork. The public release uses
  independent procedural avatars and no game music.
- Gartic Phone is a third-party name; this is an unofficial, non-affiliated
  fan homebrew project, not an official port or a distribution of the commercial
  game's art, code, sound or web content.
- font8x8 basic bitmap table (unused fallback): public-domain Daniel Hepper,
  Marcel Sondaar and IBM VGA font notice remains in include/font8x8.hpp.
