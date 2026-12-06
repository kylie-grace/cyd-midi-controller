# CYD MIDI Controller — Freenove platform integration

This branch preserves the original project and adds a documented downstream
integration. Upstream README content remains below its entry-point link.
The guide does not change source/dependency license boundaries.

- Original source: https://github.com/NickCulbertson/CYD-MIDI-Controller
- Retained base: 953f2a13fc897524b247a07620cf1e331b808782
- Reviewed development head: 4d5ef8c30d683abed22a1e335828e5c3a424b5cc
- Qualified code checkpoint: e2a42ea3e3f0a035b20faaf0812933749c63cbc4
- Root source license: MIT; dependencies/assets remain separate.

## Downstream changes and date

Modified by ESP32 Platform contributors during 2026-11-22 through 2026-12-05;
this integration/publication note was prepared 2026-12-05. Original authorship,
source history and required notices are retained.

Preserves KEYS, BEATS, ZEN, DROP, RNG, XY PAD, ARP, GRID, CHORD and LFO. Adds a FNK0104S scaled differential display/touch adapter, USB MIDI host alongside conditional NimBLE/BLE, checked Launcher return, NVS-erase guards and isolated nonpersistent BLE storage. This is the strongest source-family match to the screenshot, not an identified exact Paul fork.

The roomier menu revision moves Launcher into a compact upper-right header,
grows mode icons40→56 logical pixels, enlarges labels and makes names tappable.
All ten modes remain; original-board and musical-mode screens are unchanged.
Exact production menu draw/dispatch checks pass for both variants, including
all153600 physical touch pixels. The roomier765056-byte raw app is installed and independently ROM-verified in its existing slot; settings and other app/store regions are unchanged. The owner accepts the updated UI; individual touch/return and MIDI remain pending.

## Build and source

Read [Freenove build/transport](FREENOVE.md) and freenove-build.json. Use installed Arduino CLI1.5.1/core3.3.12 full NimBLE/TinyUSB SDK and exact library pins. platformio.ini only stages dependencies. Preserve case-sensitive CYD-MIDI-Controller sketch naming and both linker wraps.

The maintained workstation builds are recorded; a fresh external developer
machine has not been qualified. A documentation/notice-only publication commit
is not a new firmware build or physical result.

## Integration and data ownership

The current765056-byte raw app, code e2a42ea /0.1.0-launcher.2, is installed
and independently ROM-verified in the existing OTA3 slot. Settings/boot/table/OTA
prefix is byte-identical; all other apps, entire Outrigger store and unused tail
match the verified baseline before/after.4.5MiB remains free, with no store resize.
The initial .1 menu and visible Launcher return are owner-confirmed; the owner accepts the updated UI; automatic USB return and real MIDI remain pending. USB host takes the
shared PHY, so PC serial is not promised while it runs. Actual USB/FM1/BLE
compatibility requires separate tests.

On managed firmware install only a measured/checksummed ESP32-S3 raw app through
Launcher after verified current flash/SD backups and live ownership checks.
Never substitute a generated factory image, bootloader or partition table.
Use dynamic allocation rather than reserving all remaining flash for an app.

## Qualification

Roomier launcher.2 installed/image-verified and UI owner-accepted; automatic USB return and real MIDI pending.

Source inspection, host tests, successful compilation, ROM image verification
and actual hardware/owner use are distinct. Detailed pedal/update/store, second
Mac, outage/hold/profile and full-image restoration checks must not be inferred
from another result. Public binary/license clearance is separate from source
publication. No private backups, runtime pairing state or test ZIPs are included
as approved public artifacts.
