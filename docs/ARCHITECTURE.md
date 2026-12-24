# Architecture

## CPU and display

ARM9 runs C++17 App, Session, Transport, UI, package and storage modules.
ARM7 handles system services, firmware-independent homebrew startup and the
paired DSWiFi driver. Both CPU libraries build from the included source.
Two 256×192 8-bit software framebuffers (96 KiB total) map to hardware
bitmap backgrounds. Palette writes are CPU writes from DTCM; ordinary RAM
framebuffers are cache-flushed before copying to VRAM. Avatar rendering is
independent 2D geometry; no 3D commercial engine.

## Local wireless and eight players

The host owns room admission, player slots, game mode, timers, chain
assignment and result cache. One host plus seven peers. Normal mode sends
text/drawing around the chain; contributor is (chain + round) mod players.
Other mode programs specify stages and reveal behavior. Session messages
are carried by a reliable object-fragment transport with sequence IDs,
ACKs, CRC32, retry, timeout and duplicate suppression.

The DS host uses CMD/REPLY polling rather than relying on arbitrary DATA
traffic at eight-console load. Host packets carry a target AID byte; other
clients ignore the application payload but can respond in their assigned
reply slot. Empty polls every 33 ms give clients transmission opportunities.
The application protocol is 10 in this edition; room game IDs are 0x47504441
and 0x47504442. Separate boot format remains compatible with the extracted SDK.

Installed and limited guests can share a compatible room. A downloaded
guest is bound to the host MAC/nonce/build/channel; the guest's local roster
and cached images are separate from transmission state. A fresh connection
identity and per-peer transport session reject stale fragments and ACKs
after a reconnect. MAC and CRC are routing/integrity mechanisms, not
cryptographic authentication. Local wireless has no strong encryption or
adversarial-security guarantee. Lobby rejoin is not full interrupted-match
recovery.

## Memory

The baseline DS has 4 MiB main RAM. App is placement-constructed in zeroed RAM,
not serialized as a huge ROM object. Drawing editor has 40,960 pixels;
canonical packed image is 20,480 bytes, 4 bits per pixel; 16 drawing colors.
Four undo snapshots need 80 KiB. Archive metadata has up to 8×8 entries;
image payloads allocate on demand, compress losslessly where beneficial,
and use bounded capacities. Raw worst case for 64 image slots is 1.25 MiB,
before allocator/metadata overhead. Not every mode uses all slots. This is
a capacity calculation, not a measured peak.

Transport uses 32-byte headers, 160-byte fragments, per-peer ACK and receive
bitsets; object limit 20,512 bytes, dynamically allocated only when needed.
Avatar photo dimensions are 96×160 (15,360 bytes). The six presets are
independently generated and cached; portraits are encoded with length,
palette version and CRC, and verified before replacing a cache. Roster and
photo receipts must match before start. The editor head buffer is 25,600 bytes.
The guest excludes profile/file editing, and does not embed a download resource.

Download package limits are 1,400 KiB. Only the compressed guest needs a
mutable RAM copy for room binding; startup, menu and icon remain immutable.
Release it before normal gameplay. The default public host embeds zero bytes.
ARM7 and ARM9 share a paired driver ABI; both must be rebuilt together.

## Power

The app keeps input, radio and time progression active even if drawing is
skipped. See POWER.md for measured work rather than assumed battery savings.

### Linked image sizes, public build

GNU arm-none-eabi-size reports host ARM9 text 296,428, data 324,
BSS 624,256 bytes; guest text 170,620, data 232, BSS 579,108 bytes.
These section totals exclude dynamic heap use and are not measured peak
DS memory. ROM file sizes include headers, banner, padding and ARM7.
