// SPDX-License-Identifier: MIT
// New adapter around TinyUSB's existing MIT MIDI host APIs, not a copy of the
// GPL FM1 Buddy/Outrigger applications. No USB class/descriptor parser added.
#include "midi_host.h"

#if defined(CYD_FREENOVE)
#include <Arduino.h>
#include <esp_private/usb_phy.h>
#include <tusb.h>

#if !defined(ARDUINO_USB_MODE) || ARDUINO_USB_MODE != 1
#error "CYD USB host requires USB Serial/JTAG mode, without TinyUSB device autostart"
#endif
#if !CFG_TUH_ENABLED || !CFG_TUH_MIDI
#error "The pinned SDK must provide the TinyUSB MIDI host class driver"
#endif
static_assert(CFG_TUH_MIDI_TX_BUFSIZE >= 4 && CFG_TUH_MIDI_TX_BUFSIZE % 4 == 0,
              "USB-MIDI packet FIFO must hold complete four-byte packets");

namespace {
constexpr uint8_t kPort = 0, kNoInterface = 0xFF; // ESP32-S3 internal FS OTG
usb_phy_handle_t phy = nullptr;
bool hostOwned = false, running = false, stopping = false;
uint8_t outputInterface = kNoInterface;
uint32_t outstandingBytes = 0;

void detached(uint8_t index) {
    if (outputInterface != index) return;
    outputInterface = kNoInterface;
    outstandingBytes = 0;
}
} // namespace

namespace cydmidiusb {
bool begin() {
    if (running) return true;
    // Do not take over another stack or an incompletely released instance.
    if (hostOwned || phy || tuh_inited() || tud_inited()) return false;
    usb_phy_config_t config = {};
    config.controller = USB_PHY_CTRL_OTG;
    config.target = USB_PHY_TARGET_INT;
    config.otg_mode = USB_OTG_MODE_HOST;
    config.otg_speed = USB_PHY_SPEED_UNDEFINED;
    if (usb_new_phy(&config, &phy) != ESP_OK) return false;

    tusb_rhport_init_t init = {};
    init.role = TUSB_ROLE_HOST;
    init.speed = TUSB_SPEED_FULL;
    if (!tuh_rhport_init(kPort, &init)) {
        // Initialization may have partially created the host's OS resources.
        hostOwned = tuh_inited();
        (void)end(); // retain ownership/PHY if teardown fails, never free live DMA
        return false;
    }
    hostOwned = running = true;
    stopping = false;
    outputInterface = kNoInterface;
    outstandingBytes = 0;
    return true;
}

bool connected() {
    return running && !stopping && outputInterface != kNoInterface &&
           tuh_midi_mounted(outputInterface) && tuh_midi_get_tx_cable_count(outputInterface) > 0;
}

void poll() {
    if (!hostOwned || stopping) return;
    // No wait for an event; TinyUSB runs its callbacks in this same task.
    tuh_task_ext(0, false);
    if (!connected()) return;
    // Output-only app: consume at most one fixed RX FIFO per poll so incoming
    // pedal traffic cannot fill it and stall the class driver's receive path.
    uint8_t ignored[64];
    (void)tuh_midi_packet_read_n(outputInterface, ignored, sizeof(ignored));
    (void)tuh_midi_write_flush(outputInterface);
}

bool send(uint8_t status, uint8_t data1, uint8_t data2) {
    Packet packet;
    if (!frame(status, data1, data2, packet)) return false;
    poll();
    if (!connected()) return false;
    // This adapter is the sole writer and only writes complete packets. Driver
    // FIFO capacity and all writes/drains are multiples of four, so this API
    // accepts the whole packet or none; false never creates a partial retry.
    if (!tuh_midi_packet_write(outputInterface, packet.bytes)) return false;
    outstandingBytes += 4;
    (void)tuh_midi_write_flush(outputInterface);
    return true;
}

bool readyToStop() { return outstandingBytes == 0; }

bool end() {
    running = false;
    stopping = true;
    if (hostOwned && !tuh_deinit(kPort)) return false;
    hostOwned = false;
    outputInterface = kNoInterface;
    outstandingBytes = 0;
    if (phy) {
        if (usb_del_phy(phy) != ESP_OK) return false;
        phy = nullptr;
    }
    stopping = false;
    return true;
}
} // namespace cydmidiusb

// TinyUSB's strong application callbacks replace the SDK's weak empty stubs.
// It owns descriptor validation and reports only mounted MIDI interfaces.
extern "C" void tuh_midi_mount_cb(uint8_t index, const tuh_midi_mount_cb_t *info) {
    if (!running || stopping || !info || !info->tx_cable_count || outputInterface != kNoInterface) return;
    outputInterface = index; // first output-capable MIDI interface, cable zero
    outstandingBytes = 0;
}

extern "C" void tuh_midi_umount_cb(uint8_t index) { detached(index); }

extern "C" void tuh_midi_tx_cb(uint8_t index, uint32_t completed) {
    if (index != outputInterface) return;
    outstandingBytes = completed >= outstandingBytes ? 0 : outstandingBytes - completed;
}

#else
// Original CYD/other ESP32 boards retain BLE without requiring USB-OTG headers.
namespace cydmidiusb {
bool begin() { return false; }
void poll() {}
bool connected() { return false; }
bool send(uint8_t, uint8_t, uint8_t) { return false; }
bool readyToStop() { return true; }
bool end() { return true; }
} // namespace cydmidiusb
#endif
