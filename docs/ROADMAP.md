# Known limits and roadmap

- [ ] Flashcart smoke test of both public ROM builds on DS/DS Lite.
- [ ] Test DSi and 3DS/2DS DS mode with the public build.
- [ ] Verify eight physical consoles, repeated games, all nine modes, busy
  local RF, join/leave, and mixed installed/limited rooms.
- [ ] Compare download times and loss rates with historical measurements,
  using locally supplied lawful station input and real hardware.
- [ ] Measure power at the battery and compare full-discharge runtime.
- [ ] Improve public procedural portraits, distinct option geometry and
  accessibility. Imported appearance records are interpreted by the new
  renderer; likeness to Nintendo models is not intended.
- [ ] Add optional independently licensed original audio, if contributors
  supply it. Public release is silent.
- [ ] Add public CI using pinned accessible toolchain packages and hardware
  test reports, plus optimize archive memory based on measured high-water marks.
- [ ] Explore robust interrupted-match recovery beyond lobby reconnection.

There is no verified current real-console boot, RF eight-device guarantee,
physical battery result, or stock-menu compatibility proof for this release.
Download Play is deliberately resource-free in the public binary. A missing
private input is an expected limitation, not a need to download proprietary
software from the internet. Prior private builds and public release are
incompatible; prior profile/drawing files are not modified.
