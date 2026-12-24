# Download Play and local wireless implementation

The existing hardware-compatible sender is retained, separated from any
proprietary input. A local optional package consists of a privately supplied
compatible signed startup, menu, compressed homebrew guest and icon.
The signed startup bytes remain unchanged; the project does not generate
Nintendo signatures or publish keys, station images or retail software.
The default public bundle size is zero and the host reports it missing.

DownloadPackage parses a bounded checksummed resource; DownloadPayload
allocates only the guest-sized mutable copy, keeps other bytes immutable
and inserts the per-room guest boot record. The record is a 32-byte
application-level structure with host MAC, nonce, build, channel and CRC.
It binds a guest to the intended room; it is not a security credential.

## Sender and speed

The project keeps one DownloadSender state machine per distinct receiver
MAC, up to seven, rather than doing seven sequential full transfers.
DownloadBroadcast groups receivers at matching phase/chunk and passes a
recipient AID bitmask through the ARM9 queue to ARM7. Reassociation can
change AID without changing identity. Individual replies advance each
receiver, with shared broadcast packets when possible. The scheduler
tracks control acknowledgements, lost replies, final queue drain and
receiver departure. It never delivers a peer merely because another
peer completed. Late receivers and weak peers may extend group time.

Startup program chunks are 490 bytes; the application and wireless frame
overhead are accounted separately. The station codec compresses the guest
and preserves the unique room-binding record in a patchable form. The
paired driver supports bounded queue credit, stock-receiver filtering,
and distinct firmware/manager reply timing. It permits only one outstanding
Download Play command, including hardware retries; new commands do not
overwrite pending ones. Adaptive pacing derives its interval from actual
packet length and recipient count, with backoff from loss and recovery
after sustained good progress. Minimum nominal service periods are 2 ms
(station) and 4 ms (startup); larger groups and retries increase that.

For lawful private tests, see BUILD.md. Do not commit or distribute private
inputs, prepared packages or the resulting resource-bearing ROM.
Synthetic fixtures exercise package and transfer reconstruction but do not
pass stock firmware authentication; private input structural checks do not
establish authenticity. The public SDK uses the same sender and paired
driver, with a separate minimal example.

## Historical measurements (not current release)

The user reported single-guest v0.8.11 physical-console observations:
41 s (3DS host to DS), 42 s (DS host to 3DS), and 51 s under weaker reception.
They were individual samples, not averages, and did not measure eight peers.
An older full-room planning estimate was roughly three minutes, not a tested
guarantee. Current model timing is not real-world loading time. The public
edition hasn't undergone new real-hardware Download Play verification.
