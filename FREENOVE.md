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

Use BACK within a mode to reach its menu, then tap Launcher at the bottom to
return. Return checks the S3 APP_TEST header, stops notes, waits a bounded time
for USB output completion, checks USB shutdown and uses the existing timer-wake
boot path. An unavailable Launcher/failed drain/cleanup keeps the app running
with an error. No new bootloader, OTA metadata write or shared NVS reset.

No app settings partition or SD filesystem is used. BLE/SDK radio initialization
may use shared SDK state; it is not a claim that every runtime flash byte stays
identical. The updater must preserve existing app images/data. No MIDI clock
receiver, SysEx updater or pedal firmware write is added.

## Build and install

Read the umbrella project instructions and enter its F:-only environment.
Build with scripts/Build-Firmware.ps1 -Component CYDMidiController. Only this
task may use -CydStorageException under the recorded1GB owner allowance; default
20GB reserve remains in place otherwise. Dependencies/toolchain are pinned in
platformio.ini and reuse the installed Launcher-compatible SDK. Host checks and
hardware observations belong in the umbrella audit/status register.

The partitions.csv here is BUILD-ONLY size metadata. Never flash it, a merged
factory image, a generated bootloader or arbitrary prebuilt CYD firmware onto
the existing platform. Measure/check firmware.bin, identify the exact Freenove,
back up live data, then let Launcher allocate an independent app slot. Current
capacity is not a permanent four/five-app layout. Existing original backups,
app/store ownership and recovery instructions remain authoritative.

Current state: port source and host checks in progress, not yet compiled or
hardware-qualified. See the coordinating repository's docs/STATUS.md and issue11
for actual installed state. Compilation and host mocks do not establish real
display/touch, USB/FM1 or BLE operation.

## Licensing

Original source remains MIT, Copyright2025 Nick Culbertson. New platform files
are MIT, ESP32 Platform contributors2026. Actual dependency notices retained in
third_party include TinyUSB MIT and TFT_eSPI's MIT/Adafruit BSD/Bodmer FreeBSD
notices, with SensorLib notice. SDK/Arduino and bundled component obligations
remain separate; private builds are not public-distribution clearance. No GPL
FM1 Buddy/Outrigger application or Freenove noncommercial source was copied.
Preserve source history, notices and eventual LGPL relinking materials when
preparing any future public binary release; public publication is not authorized.
