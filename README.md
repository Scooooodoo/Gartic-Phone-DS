# Gartic Phone DS

An unofficial Nintendo DS homebrew drawing-and-guessing party game for up to
eight people on local wireless. Built for the physical dual-screen, stylus
experience. This repository is the first public-source edition of the existing
Gartic Phone DS project, not a fresh rewrite.

**Release v0.8.24 — public-source edition.** Original game logic and local
wireless implementation from v0.8.23, plus public-distribution cleanup.

## Screenshots

<table><tr>
<td><img src="docs/screenshots/home.png" width="256" alt="Home menu"></td>
<td><img src="docs/screenshots/lobby.png" width="256" alt="Eight-player lobby"></td>
<td><img src="docs/screenshots/modes.png" width="256" alt="Mode selection"></td>
</tr><tr>
<td><img src="docs/screenshots/avatar.png" width="256" alt="Public avatar editor"></td>
<td><img src="docs/screenshots/drawing.png" width="256" alt="Drawing canvas"></td>
</tr></table>

Screens are desktop captures from the same game renderer using scripted input,
not photographs or a new physical-hardware verification.

## Features

- Up to eight players (one host, seven guests) over local DS wireless.
- Nine modes: Normal, Knock-off, Animation, Icebreaker, Complement, Masterpiece, Story,
  Secret and Sandwich (see the mode selector for actual rules).
- Touch drawing, 16 colors, eraser, undo, writing keyboard and configurable timers.
- Host-led reveal of complete chains, cached results, room chat and reactions.
- Local Play with installed copies; optional Download Play host/guest workflow
  with shared transfers and automatic room association.
- Independent avatar editor, six guest presets, optional installed-side profile,
  drawing and animation export; guest does not require filesystem assets.
- Idle-screen retention and cooperative waiting for lower software workload.

## Getting started

Copy the public `GarticPhoneDS.nds` to your homebrew launcher/flashcart.
On each installed console choose Multiplayer → Local Play; one player hosts
and other players join the room and choose Ready. Start after all guests
are ready. Use the same public release on every device (protocol 10).

The separate `GarticPhoneDS_Guest.nds` is the limited development guest; its
boot record must be bound to a room by the optional download host. It is not
a replacement for the installed host.

**Important:** the public binary contains no Nintendo-signed startup program.
Stock-menu Download Play requires a separate compatible private local input
and a locally built host. It is intentionally not enabled by the distributable
binary. See [build instructions](docs/BUILD.md) and
[Download Play design](docs/DOWNLOAD_PLAY.md).

## Hardware and verification

| Target | Status |
| --- | --- |
| DS / DS Lite | Primary target; requires a homebrew launcher for installed play |
| DSi / DSi XL | DS compatibility mode target; new release not physically tested |
| 3DS / 2DS family | DS compatibility mode target; historical Download Play observations exist, new release not physically tested |
| melonDS | Intended development emulator; no fresh firmware boot or emulator RF validation of this release |
| Linux desktop | Portable renderer, protocol, and driver regressions (see verification) |

No internet service, Nintendo Network or Nintendo SDK is required. A stock
Download Play receiver uses DS mode, not 3DS-native download software.
A flashcart or other suitable homebrew launcher is required for the installed host.

## Build and contribute

See [BUILD.md](docs/BUILD.md) for toolchain setup and exact pinned package
versions. `make` builds the ARM9 host, limited guest and paired ARM7 core.
`make test` exercises portable gameplay, radio state machines and UI.
See [technical architecture](docs/ARCHITECTURE.md),
[Download Play](docs/DOWNLOAD_PLAY.md), [power](docs/POWER.md),
[verification](docs/VERIFICATION.md), and [release history](CHANGELOG.md).
The reusable wireless/Download Play components are maintained alongside the
game in [DS-Download-Play-SDK](https://github.com/Scooooodoo/DS-Download-Play-SDK).

## Limitations and roadmap

See [ROADMAP.md](docs/ROADMAP.md). In particular, this version is not
eight-console RF-certified, has no measured battery-runtime improvement,
and uses changed public avatar visuals and a separate save directory.
Do not attach ROM dumps, firmware, capture data containing personal information,
or private prepared packages to bug reports. Include version, hardware,
number of peers, steps, and visible error messages.

## License

[MIT](LICENSE) for project-authored code; [third-party credits and licenses](THIRD_PARTY.md).
This fan project is not affiliated with Nintendo or the creators of Gartic Phone.
