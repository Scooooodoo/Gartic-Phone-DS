# GPDS wireless driver changes

Pinned upstream: blocksds/dswifi revision 02f193979c945b41386f5b5050f7cc426a999484 (BlocksDS 1.24).

- Enlarged the dedicated CMD area from 320 to 640 bytes: MAC RAM 0x0780..0x09ff. Ordinary TX ends at 0x0780. Beacon and RX areas are unchanged.
- Bounded the ARM7 pending TX array to 1888 bytes and corrected its halfword capacity check so it fits the smaller ordinary TX area.
- Added Wifi_DownloadPlayBeacon for the complete 136-byte vendor field, binary association SSID, no public SSID element, and stock five-byte TIM with DTIM period two. Ordinary beacons keep their original format.
- Bounded ordinary SSID copying to the supplied length; removed the old unconditional 32-byte read.
- ARM7 resets per-beacon field offsets, preserves Download Play advertisement bytes, and checks the connection-allow flag without interpreting them as SDK game data.
- Added Wifi_MultiplayerDownloadReceiverMode. Stock REPLY frames omit the SDK application's AID byte; peers are resolved by associated source MAC and the callback begins immediately after the IEEE header. Ordinary game framing is unchanged.
- Invalid AIDs in both client lookup functions now release the client spinlock and restore interrupt state before returning. tests/dswifi_tests.c executes these actual functions with hardware substitutes.
- Added Wifi_DownloadPlayIdleReady to wait for hardware idle before starting the gameplay host.

Through v0.4.2, Wifi_MainStruct and other shared-memory layouts were unchanged. v0.4.3 appends sixteen bytes of CMD diagnostics. Both CPU libraries are compiled from this tree and must be paired. The earlier installed-copy emulator regression reached all reveals but stalled on guest return to the lobby. v0.4.8 now passes the complete native Download Play route and one downloaded-guest match through lobby return in melonDS 1.1. Physical RF and sustained repeated-game reliability remain unverified.

## v0.4.2 CMD polling correction

ARM7 clears host bit zero from the on-air guest mask, counts the associated AID bits for reply timing instead of authenticated client entries, and uses the actual queued CMD frame length in the contention timeout. The public API mask still includes the host. tests/download_cmd_tests.c executes the actual register setup with MAC/register substitutes; the old one-guest mask 0003 fails and the corrected mask 0002 passes. Shared-memory layouts remain unchanged. Physical Download Play discovery/name-stage failure is reported by the user; corrected stock-menu boot is still unverified.

## v0.4.3 association correction and completion diagnostics

ARM7 emits the required C000 marker bits in the association response AID, while internal client IDs and masks stay plain. The request parser starts at the actual IEEE body offset, bounds element lengths, scans the declared rate list, stops after authentication rejection and supports the reassociation fixed fields and response type. tests/download_association_tests.c executes the actual generator/parser with simulated MAC I/O and client-table functions. The old response emits 0001 and fails; corrected C001, rate, bounds and reassociation checks pass.

Sixteen bytes at the end of Wifi_MainStruct record ARM7 CMD launches (including retries), completion IRQs, status-5 failures and last hardware status/missing flags. Wifi_MultiplayerGetCommandStats exports them; Radio displays differences from the start-of-attempt baseline. Both libraries and the ARM7 core must be rebuilt after this layout change. Command/association format changes pass ASan/UBSan and a native installed-copy game, but corrected physical Download Play boot remains unverified.

## v0.4.7 stock receiver filtering and deterministic builds

The stock receiver mode requests ordinary Data+CF-Ack and header-only multiplayer replies through unused bit 0x0200 of reqFlags. ARM7 refreshes the policy on mode changes, preserving normal source/destination filtering. ARM9 verifies associated source and destination addresses, accepts the exact empty stock frame as liveness and retains normal SDK framing for game packets. The shared-memory layout is unchanged. Source lists are sorted and archives recreated after changes so clean and incremental builds have deterministic member order.

## v0.4.8 stock receiver command timing

While WFLAG_REQ_DOWNLOADPLAY_RX and the new WFLAG_REQ_DOWNLOADPLAY_BOOT bit (0x0400) are both set, ARM7 uses the original Download Station host's 0x0106-microsecond firmware reply slot instead of the generic payload calculation. The command body, IEEE duration, hardware reply/total-time registers and command countdown derive from the same slot. One receiver gets 0x0200 total duration. Download Station needs ordinary timing (0x016A and 0x0264 for the current 38-byte reply frame). The application recognizes its ten-space name, then clears only the bootstrap timing bit before queuing subsequent commands. Stock receive filtering remains enabled. Receiver-mode startup sets both bits; disabling it clears both.

tests/download_cmd_tests.c executes both policies against independent reference constants. The actual Radio send adapter is also tested across the firmware/station transition. The uploaded stock receiver reproduces the old name stall in melonDS and passes that stage with the shorter slot; the downloaded station transfers its menu after normal timing is restored. No shared-memory fields or regular game timing are changed. Physical DS Lite / 3DS RF confirmation remains necessary.

## v0.5.0 active-radio power policy

Wifi_NTR_DisableTempPowerSave previously cleared POWER_TX bit 1, allowing automatic sleep at the end of the post-beacon interval. It now sets the inhibit bit through active_power.h, preserving unrelated control bits and the existing Power_048 write. Shutdown still uses the normal hardware mode/reset path. The actual register-write regression in tests/download_filter_tests.c fails with the former operation and passes with the correction. The stock firmware/station command timing, receive-filter flags and shared structure layout are unchanged.

Hardware semantics reference: https://melonds.kuribo64.net/board/thread.php?pid=6109 . The local melonDS 1.1 Wifi.cpp implementation was also inspected. A native pre-correction two-download run booted both guests but stalled at association with the host power-state register reporting asleep. Final emulator results and physical verification limits are in docs/Build_Status.md.


## v0.5.0 empty RX record / DMA safety

A native eight-console match exposed packet bytes in txbufWrite/txbufRead.
The crash savestate contained exactly 131,072 bytes repeated from the 4,960-byte
hardware RX ring, starting at the zero-length record's destination. ARM7 DMA3
interprets a zero halfword count as 65,536 transfers. Wifi_MACRead and
Wifi_MACWrite now return before touching DMA for nonpositive lengths. The RX
queue skips records with fewer than two IEEE bytes without parsing their frame
control or forwarding them, and discards a pending hardware ring whose claimed
record is larger than that ring. Normal positive-size copies and stock Download
Play framing are retained. Shared structure layout and OTA protocol are unchanged.

The actual MAC/RX code regression substitutes only registers, DMA execution and
frame classification. It verifies zero/negative lengths, odd and wrapped copies,
an empty record preceding valid data, oversize records and adjacent TX cursors.
With the old MAC functions it fails on the first zero DMA count. Native capacity
results and physical test limits are recorded in docs/Build_Status.md.

The gameplay adapter now uses native host CMD/client REPLY polling. The paired ARM9 adds Wifi_MultiplayerGetOwnAID to filter targeted command payloads; it reads the existing shared AID without changing the shared structure. See source/radio.cpp and tests/download_radio_tests.cpp. Stock receiver mode is still scoped to Download Play transfers.


## v0.7.1 experimental Wii Mii reception

- Retain the raw Nintendo vendor IE prefix in the shared access-point structure, accepting valid 24-byte prefixes with short payloads (Mii Channel uses 44 bytes total). Preserve the existing private 48-byte DSWiFi payload's game-ID byte order and fields. Clamp the private name count and bound IE reads.
- Add Wifi_MultiplayerClientReplyTxFrameNative(), which queues the native port bytes directly after the IEEE header, omitting the private AID/padding. Existing gameplay calls retain their byte layout. Validate native input lengths and preserve queue-full behavior.
- The game selects these APIs only inside the full-version Wii import mode. It checks GGID 0x412 and the native nickname payload, accepts beacon types 0 and 1, uses the normal open authentication/association and CMD/REPLY hardware path, and restores idle before retry/exit.
- The appended access-point fields change the paired shared layout. Build and deploy the included ARM7 and ARM9 together; do not mix these libraries with a stock ARM7 binary.
- Tests execute the real vendor decoder, ARM9 queue writer/dispatcher and Radio receive path. Physical Wii interoperability remains to be tested; no SDK or commercial receiver code is compiled into the importer.


## v0.7.2 native Wii association correction

- Add Wifi_ConnectNintendoAP() as an opt-in native join path. The ordinary Wifi_ConnectOpenAP() path continues to use the freshly discovered advertised SSID.
- The native path constructs the 32-byte SSID after the final BSSID match: four raw GGID bytes, two latest TGID bytes, two reserved zero bytes and 24 zero child bytes. It replaces empty and nonempty beacon SSIDs, matching the supplied retail game's ARM7 StartConnect behavior. A changed GGID is rejected; a refreshed TGID is used.
- Disconnect and ordinary connection requests clear the native join choice. No ARM7/ARM9 shared-layout or on-air gameplay changes are needed.
- Add a read-only Wifi_GetConnectionInfo() snapshot for driver mode/authentication/retries/channel and the actual association SSID. The Wii transfer screen displays these values rather than inferring them from the selected beacon.
- tests/wii_association_tests.c executes the real ARM9 rescan/state machine and the real ARM7 management frame writer in one test. It checks the SSID bytes placed in the queued association request, fresh TGID use, advertised SSID lengths 0/16/32, identity checks and normal join behavior after native disconnect.

## Public edition

The history above refers to earlier private QA reports. The current
public-source release excludes those private captures and binaries.
See ../../docs/VERIFICATION.md and ../../docs/DOWNLOAD_PLAY.md for
current test evidence and limitations.
