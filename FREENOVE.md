# Freenove FNK0104S Launcher port

Private development branch: feature/freenove-launcher. Upstream source is
NickCulbertson/CYD-MIDI-Controller953f2a13fc897524b247a07620cf1e331b808782,
retained with original history and MIT notice. This is the strongest match to
the owner's screenshot, not a claim to be Paul's unidentified exact variant.

The port keeps all ten original modes. A320x240 logical sprite scales onto the
480x320 ST7796; FT6336 input uses the inverse mapping. Only changed horizontal
pixel spans transfer to SPI. Electric Pink is the Freenove profile's primary
accent; musical mode colors/controls remain upstream. Original-board display/
XPT2046 paths remain conditional. Other-board compilation is not yet verified.

MIDI mirrors to the original Bluetooth peripheral interface and the pinned
SDK's TinyUSB MIDI1.0 host driver. USB needs the established externally powered
OTG arrangement and a class-compliant MIDI device such as the FM1. The native
USB PHY switches to host role, so PC USB serial may disappear while this app
runs. BLE requires a suitable MIDI central; it is not generic audio Bluetooth.
The controller generates MIDI events, not audio or new pedal firmware.

Use BACK within a mode to reach its menu, then tap Launcher at the upper right to
return. Return checks the S3 APP_TEST header, stops notes, waits a bounded time
for USB output completion, checks USB shutdown and uses the existing timer-wake
boot path. An unavailable Launcher/failed drain/cleanup keeps the app running
with an error. No new bootloader, OTA metadata write or shared NVS reset.

No app settings partition or SD filesystem is used. NVS/NVS-key erases are blocked
in this app, including Arduino's automatic reset fallback. BLE uses a nonpersistent
empty store, so this app cannot load/delete another firmware's saved BLE bonds.
Forced authentication is disabled; retained BLE bonds are not a feature here.
Other SDK radio initialization may use shared state; this is not a claim that
every runtime flash byte stays identical. The updater preserves other apps/data. No MIDI clock
receiver, SysEx updater or pedal firmware write is added.

## Build and install

Read the umbrella project instructions and enter its F:-only environment.
Build with scripts/Build-Firmware.ps1 -Component CYDMidiController. Only this
task may use -CydStorageException under the recorded1GB owner allowance; default
20GB reserve remains in place otherwise. The build reuses installed Arduino CLI
1.5.1/core3.3.12, with the full Bluetooth/NimBLE and USB-MIDI-host SDK. The existing
Launcher bootloader handles return independently of an application's SDK.
freenove-build.json pins the board/core and flags; platformio.ini is only a
dependency-staging profile, not a supported pio run target. Actual SDK hashes and
library commits are checked before compiling. No shared SDK is overwritten. Host checks and
hardware observations belong in the umbrella audit/status register.

The partitions.csv here is BUILD-ONLY size metadata. Never flash it, a merged
factory image, a generated bootloader or arbitrary prebuilt CYD firmware onto
the existing platform. Measure/check firmware.bin, identify the exact Freenove,
back up live data, then let Launcher allocate an independent app slot. Current
capacity is not a permanent four/five-app layout. Existing original backups,
app/store ownership and recovery instructions remain authoritative.

Current installed code is e2a42ea3e3f0a035b20faaf0812933749c63cbc4,
version0.1.0-launcher.2. Build20261205-151339-cydmidicontroller-c874771c produces
765056bytes, SHA256
248c6e0342d19e3145a0d88d787eec1d1c1fa3ce3edaf8b249409529ff1a5196.
S3 header/checksum/appended SHA and production compile pass. Prior foundation
checks cover65 host groups; the added menu checks use actual production draw/
dispatch functions for both boards and every153600 physical touch pixels.

The new raw app is independently ROM-verified in the existingAC0000/C0000 slot.
Fresh settings/boot prefix is byte-identical, and all other apps, entire Outrigger
store and free tail verify before/after. No table, NVS/OTA, SD or other app write.
There is4.5MiB unallocated space. An explicit restart was issued after verification;
the owner visually accepts the updated UI ("Awesome it’s perfect"). Individual
mode/name taps, automatic USB return and real USB/FM1/BLE qualification remain pending.
The initial .1 menu was visible in an owner photo and returned to a visible
Launcher, but native USB needed a manual reset before this update; automatic
USB return is not yet qualified. The SD library still holds the older .1 image.

See coordinating docs/STATUS.md, docs/CYD_MENU_UPDATE.md and issue11 for complete
installed/recovery state. The core's generic arduino-lib-builder descriptor is
not this source identity; use the raw SHA/build manifest and runtime version.
Compilation, image readback, physical GUI and real MIDI are separate results.

## Licensing

Original source remains MIT, Copyright2025 Nick Culbertson. New platform files
are MIT, ESP32 Platform contributors2026. Actual dependency notices retained in
third_party include TinyUSB MIT and TFT_eSPI's MIT/Adafruit BSD/Bodmer FreeBSD
notices, with SensorLib notice. SDK/Arduino and bundled component obligations
remain separate; private builds are not public-distribution clearance. No GPL
FM1 Buddy/Outrigger application or Freenove noncommercial source was copied.
Preserve source history, notices and eventual LGPL relinking materials when
preparing any future public binary release. Public source-fork publication is
authorized; public binary/package distribution has separate unresolved obligations.

## Roomier Freenove menu

Owner photo confirms the initial version boots and displays all ten mode icons;
physical touch/return and actual MIDI qualification are separate. The next
0.1.0-launcher.2 revision moves Launcher into a compact upper-right header.
Icons grow from40x40 to56x56 logical pixels, with font2 names; tapping a name
also opens its mode. Connection status stays below the grid. The shared layout
keeps draw/hit rectangles consistent, and a compile guard caps this particular
menu at ten modes. Original-board layout and the musical-mode screens remain
unchanged. Actual production drawing/dispatch host checks cover both variants
and all153600 physical touch pixels; display, fonts and return are stand-ins.
Build/deployment and physical acceptance are recorded in the coordinating STATUS.
