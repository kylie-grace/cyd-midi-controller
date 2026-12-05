// MIT, ESP32 Platform contributors, 2026. See third_party/platform/LICENSE.
// Reuse the existing Native timer-return architecture; no boot or NVS write.
#if defined(CYD_FREENOVE) || defined(CYD_RETURN_HOST_TEST)
#if !defined(CYD_RETURN_HOST_TEST)
#include <Arduino.h>
#include <BLEDevice.h>
#include <esp_app_format.h>
#include <esp_partition.h>
#include <esp_sleep.h>
#include "board_port.h"
#include "midi_host.h"
#include "launcher_return.h"
#endif

void stopAllModes();

bool cydLauncherAvailable() {
  const auto* part = esp_partition_find_first(ESP_PARTITION_TYPE_APP,
                                             ESP_PARTITION_SUBTYPE_APP_TEST, nullptr);
  esp_image_header_t header{};
  return part && part->address == 0x10000 && part->size >= 0x10000 &&
      esp_partition_read(part, 0, &header, sizeof(header)) == ESP_OK &&
      header.magic == 0xE9 && header.chip_id == 9 &&
      header.segment_count > 0 && header.segment_count <= 16;
}

bool cydReturnToLauncher() {
  if (!cydLauncherAvailable()) return false;
  stopAllModes();
  const uint32_t started = millis();
  // sendMIDI's normal bounded best-effort writes may drop a panic packet if
  // USB is busy. Before leaving, require a checked, idempotent channel-zero
  // silence sweep to be accepted; never queue or replay a Note On here.
  for (int message = -1; message < 128; ++message) {
    const uint8_t status = message < 0 ? uint8_t{0xB0} : uint8_t{0x80};
    const uint8_t note = message < 0 ? uint8_t{123} : static_cast<uint8_t>(message);
    while (cydmidiusb::connected()) {
      if (millis() - started >= 500) return false;
      if (cydmidiusb::send(status, note, 0)) break;
      cydmidiusb::poll();
      delay(1);
    }
    // A detached pedal is unreachable; the driver discards that device's
    // queue. Still drain any accepted bytes before stopping the controller.
    if (!cydmidiusb::connected()) break;
  }
  while (!cydmidiusb::readyToStop() && millis() - started < 500) {
    cydmidiusb::poll();
    delay(1);
  }
  if (!cydmidiusb::readyToStop() || millis() - started > 500) return false;
  if (esp_sleep_enable_timer_wakeup(100000) != ESP_OK) return false;
  if (!cydmidiusb::end()) {
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
    return false;
  }
  BLEDevice::deinit(true);
  cydBoardEnd();
  esp_deep_sleep_start();
  return true; // Only a host stand-in returns from deep sleep.
}
#endif
