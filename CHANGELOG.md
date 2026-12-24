# Development history

This is a source import from the latest recovered saved project, not a
reconstruction of historical Git commits. The pre-public development history
below is summarized from the project's saved release notes.

## v0.8.24 — first public-source edition

- Retain v0.8.23 game modes, chat, drawing, result caching, networking and
  screen-retention behavior.
- Retain the timer-driven Download Play service from one v0.8.23 variant and
  incorporate the delayed Wi-Fi deinitialization and unused 3D shutdown from
  the other saved v0.8.23 variant.
- Remove commercial-derived model data, native graphics executable/artwork,
  copied menu/branding and audio. Independently drawn avatar geometry replaces
  the previous graphics backend; numbered controls replace copied sprite art.
- Public save root /data/gartic-phone-ds-public and gameplay protocol 10 avoid
  confusing older private saves and incompatible portrait palettes.
- Build resource-free host/guest binaries; keep private optional integration
  behind explicit local inputs. Extract reusable SDK.
- Archive the MIT license, dependency notices and actual release verification.

## Earlier private development (not distributed here)

- v0.4.x–0.5.x: stock receiver framing, signed-startup/manager transition,
  association, command queue and hardware retry corrections.
- v0.6.x–0.7.x: dual-screen lobby, drawing/results, avatar/profile,
  interoperability and wireless stability work.
- v0.8.0–0.8.8: nine-mode gameplay, mixed installed/downloaded rooms, reconnect,
  chat, drawing and gallery export.
- v0.8.9–0.8.12: guest compression, simultaneous broadcast, pacing, late
  acknowledgements, loss/retry and receiver reconnection.
- v0.8.13–0.8.22: saved animations, UI/layout, signals, keyboard and reactions.
- v0.8.23: unchanged framebuffer retention, guest/host redraw optimization,
  timer-driven sender service and idle radio/3D power work (two variants).

Earlier measurements are historical, not new validation of this public edition.
