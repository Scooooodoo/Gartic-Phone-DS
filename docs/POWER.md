# Power optimization

Both recovered v0.8.23 variants retained unchanged framebuffers and reduced
CPU redraw/VRAM copies while keeping input, networking, clocks and animations
active. The public edition combines that behavior with the timer-driven sender
from the later variant and delayed Wi-Fi deinit from the other:
- UI copies only when the app returns a redraw; two buffers cost 98,304 bytes
  per ordinary update. Active stylus input still repaints.
- During Download Play, Timer3 wakes the cooperative thread at 1 ms; service
  deadlines are 2 ms and input/display 16 ms. Outside download it stops.
- No-IP DSWiFi leaves that timer available. Do not link lwIP and reuse Timer3.
- Radio disable is requested when leaving wireless. After at least 250 ms
  offline, deinit waits for the ARM7 acknowledgement and shuts down the radio.
  Immediate rehost/scan reuses the initialized radio rather than tearing it down.
- Unused 3D core/matrix disabled at startup. Public portraits use 2D rendering.

## Historical v0.8.23 software-work measurements
From the recovered pre-public power report (600 simulated frames per device;
same host, three interleaved runs per variant). These are not current-release
electricity or battery measurements.

| Workload | Before / after redraws | Repaint/copy reduction |
| --- | ---: | ---: |
| Idle home | 600 / 1 | 99.83% |
| Idle name entry | 600 / 1 | 99.83% |
| Practice drawing, 25% stylus | 600 / 160 | 73.33% |
| Eight-player lobby | 4,800 / 172 | 96.42% |
| Idle mixed-room chat | 1,200 / 32 | 97.33% |
| Timed writing idle | 1,200 / 43 | 96.42% |
| Timed drawing idle | 1,200 / 44 | 96.33% |
| Timed drawing, 25% stylus | 1,200 / 201 | 83.25% |

The display and backlights still consume power. Network conditions also
affect energy. No percentage reduction in watts or extension of battery life
is established. Measure battery-side average watts on the same console with
matched brightness, volume, network role, peers and scripted workload.
Reduction = 100 × (old watts − new watts) / old watts. For runtime, perform
matched full-discharge runs, report repeat count and variation.
