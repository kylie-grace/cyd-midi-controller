# Existing SDK USB MIDI host dependency

The adapter uses the MIDI 1.0 host class driver already compiled into the
pinned Launcher-compatible Arduino SDK's `libarduino_tinyusb.a`. It does not
vendor or modify that driver, copy an FM1 Buddy/Outrigger GPL implementation, or
add another USB framework. Upstream is https://github.com/hathach/tinyusb.

Read-only inspection of the existing `esp32s3` SDK reports TinyUSB0.20.1.
`class/midi/midi_host.h` contains the MIT notice retained in [LICENSE](LICENSE).
The archive exports `tuh_rhport_init`, `tuh_deinit`,
`tuh_midi_packet_write_n`, `tuh_midi_write_flush`, `tuh_midi_packet_read_n`,
`tuh_midi_mounted` and `tuh_midi_get_tx_cable_count`, with weak application
mount/unmount/TX callbacks. The configured host driver count is1. Keep all SDK
component notices/source provenance as well; this is not an MIT label for the
entire Arduino/ESP-IDF binary. The Espressif PHY API is Apache-2.0 licensed.

Exact build dependency remains the parent's `platformio.ini` SDK pin; no new
download or install was performed for this adapter. A successful host mock or
symbol inspection is not an ESP32 link or real FM1 interoperability result.

Only the first mounted output-capable MIDI interface/cable zero is selected.
Enumeration, descriptor validation, hubs and endpoint transfers stay in TinyUSB.
The small adapter frames channel messages and supported system common/realtime
messages into four-byte USB-MIDI packets. It rejects running-status bytes,
SysEx and undefined statuses. No firmware/loader/storage commands exist.

All APIs run in the main loop task. Call `poll()` each loop and during the
upstream's paced panic sequence. `send()==true` means one complete packet was
buffered; `false` means none was buffered and can be retried. There is no
application queue or replay after detach. Only the existing fixed driver FIFO
is used. `readyToStop()` counts accepted bytes not yet completed, or returns
true after detach; it does not prove pedal silence or Note Off processing.
Stop notes, service `poll()` until ready with a bounded deadline, then require
`end()==true` before Launcher/deep sleep. Failed teardown retains ownership for
another `end()` attempt. USB-host operation takes over the S3 native USB PHY;
use the established powered OTG arrangement and retain BLE as a separate path.
