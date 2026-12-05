// SPDX-License-Identifier: MIT
// USB-MIDI output adapter; the existing SDK's MIT TinyUSB host class driver
// owns enumeration/descriptors and endpoint buffering. See third_party/tinyusb.
#pragma once

#include <stdint.h>

namespace cydmidiusb {

// One USB-MIDI 1.0 Event Packet, cable zero. No running status or SysEx parser.
struct Packet { uint8_t bytes[4]; };

// Portable framing seam used by send() and host tests. Unsupported/invalid
// messages leave packet unchanged. Unused MIDI data bytes are always zero.
inline bool frame(uint8_t status, uint8_t data1, uint8_t data2, Packet &packet) {
    uint8_t cin = 0, length = 0;
    if (status >= 0x80 && status <= 0xEF) {
        cin = static_cast<uint8_t>(status >> 4);
        length = (cin == 0xC || cin == 0xD) ? 2 : 3;
    } else {
        switch (status) {
            case 0xF1: case 0xF3: cin = 0x2; length = 2; break;
            case 0xF2: cin = 0x3; length = 3; break;
            case 0xF6: cin = 0x5; length = 1; break;
            case 0xF8: case 0xFA: case 0xFB: case 0xFC:
            case 0xFE: case 0xFF: cin = 0xF; length = 1; break;
            default: return false; // data/running status, SysEx, undefined F4/F5/F9/FD
        }
    }
    if ((length > 1 && data1 > 127) || (length > 2 && data2 > 127)) return false;
    packet = {{cin, status, static_cast<uint8_t>(length > 1 ? data1 : 0),
               static_cast<uint8_t>(length > 2 ? data2 : 0)}};
    return true;
}

// Every call, including begin/end, belongs to the Arduino loop task. The host
// takes over the S3 native USB PHY: use the established externally powered OTG
// arrangement. No new task, application queue, device updater or NVS writes.
bool begin();
void poll(); // call each loop, and during paced multi-note/panic output
bool connected();

// True means one whole packet was accepted by the driver's bounded FIFO, not
// acknowledged by the pedal. False queues no packet and may be safely retried;
// no retry occurs internally, and detach never replays queued application data.
bool send(uint8_t status, uint8_t data1, uint8_t data2);

// Accepted bytes have completed (or the device detached). This is not a pedal
// Note Off/silence acknowledgement. Stop notes, poll with a bounded deadline,
// then end(). If the deadline expires, the caller decides whether to abort exit.
bool readyToStop();

// Stops the controller, then releases its PHY. False means cleanup failed;
// retry end() or stay in the app instead of entering Launcher/deep sleep.
bool end();
} // namespace cydmidiusb
