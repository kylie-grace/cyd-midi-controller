// SPDX-License-Identifier: MIT
// Freenove hardware facts and FT6336 rotation reference: MIT Launcher and
// native streamdeck-client board HALs. Original mode rendering remains intact.
#include "board_port.h"

#if defined(CYD_FREENOVE)
#include <Wire.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_heap_caps.h>
#include <TouchDrv.hpp> // Public entry point also discoverable by Arduino CLI.

#include <cstring>

extern CydDisplay tft;

namespace {
TFT_eSPI &panel() {
    // Safe even if the sketch's global sprite is constructed before this TU.
    static TFT_eSPI display;
    return display;
}

TouchDrvFT6X36 touchController;
uint16_t *previousFrame = nullptr;
uint16_t scanline[cydboard::PhysicalWidth];
bool ready = false, presented = false;
constexpr size_t FrameBytes = cydboard::LogicalWidth * cydboard::LogicalHeight * sizeof(uint16_t);
} // namespace

CydDisplay::CydDisplay() : TFT_eSprite(&panel()) {}

bool cydBoardBegin() {
    if (ready) return true;
    gpio_hold_dis(GPIO_NUM_45);
    gpio_hold_dis(GPIO_NUM_18);
    rtc_gpio_deinit(GPIO_NUM_17);
    pinMode(1, OUTPUT);
    digitalWrite(1, HIGH); // active-low audio amplifier enable: keep it off
    pinMode(10, OUTPUT);
    digitalWrite(10, HIGH);
    pinMode(45, OUTPUT);
    digitalWrite(45, LOW);

    panel().init();
    panel().setRotation(1);
    // Match the independently working Arduino_GFX ST7796 IPS profile exactly.
    // Rotation numbers alone differ between the libraries' MX/scan settings.
    panel().startWrite();
    panel().writecommand(0x36); // MADCTL: MX | MV | BGR
    panel().writedata(0x68);
    panel().writecommand(0xB6); // display scan configuration
    panel().writedata(0x80);
    panel().writedata(0x22);
    panel().writedata(0x3B);
    panel().endWrite();
    panel().invertDisplay(true);
    panel().setSwapBytes(false);
    panel().fillScreen(TFT_BLACK);
    if (panel().width() != cydboard::PhysicalWidth || panel().height() != cydboard::PhysicalHeight)
        return false;

    tft.setColorDepth(16);
    tft.setAttribute(PSRAM_ENABLE, true);
    if (!tft.createSprite(cydboard::LogicalWidth, cydboard::LogicalHeight)) return false;
    tft.setRotation(0); // mode geometry remains landscape 320x240
    tft.fillScreen(TFT_BLACK);
    previousFrame = static_cast<uint16_t *>(heap_caps_malloc(FrameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!previousFrame) {
        tft.deleteSprite();
        return false;
    }

    Wire.begin(16, 15);
    touchController.setPins(18, 17);
    if (!touchController.begin(Wire, FT6X36_SLAVE_ADDRESS, 16, 15)) {
        cydBoardEnd();
        return false;
    }
    touchController.interruptPolling();
    touchController.setThreshold(40);
    presented = false;
    ready = true;
    digitalWrite(45, HIGH);
    return true;
}

void cydPresent() {
    if (!ready || !previousFrame) return;
    const auto *pixels = static_cast<const uint16_t *>(tft.getPointer());
    if (!pixels) return;
    bool writing = false;
    for (int y = 0; y < cydboard::LogicalHeight; ++y) {
        const uint16_t *row = pixels + y * cydboard::LogicalWidth;
        uint16_t *oldRow = previousFrame + y * cydboard::LogicalWidth;
        const auto span = cydboard::changedSpan(row, oldRow, cydboard::LogicalWidth, !presented);
        if (span.empty()) continue;
        const int left = cydboard::physicalX(span.first);
        const int right = cydboard::physicalX(span.end);
        // TFT_eSprite's 16-bit buffer is already byte-swapped for SPI. Retain
        // those bytes and leave the physical panel's swapBytes setting false.
        for (int px = left; px < right; ++px)
            scanline[px - left] = row[px * cydboard::LogicalWidth / cydboard::PhysicalWidth];
        if (!writing) {
            panel().startWrite();
            writing = true;
        }
        for (int py = cydboard::physicalY(y); py < cydboard::physicalY(y + 1); ++py)
            panel().pushImage(left, py, right - left, 1, scanline);
        memcpy(oldRow + span.first, row + span.first, (span.end - span.first) * sizeof(uint16_t));
    }
    if (writing) panel().endWrite();
    presented = true;
}

bool cydReadTouch(int &x, int &y) {
    x = y = -1;
    if (!ready) return false;
    const TouchPoints &points = touchController.getTouchPoints();
    for (const TouchPoint &point : points) {
        if (point.event != TouchDrvFT6X36::EVENT_PUT_DOWN && point.event != TouchDrvFT6X36::EVENT_CONTACT)
            continue;
        const int px = point.y;
        const int py = cydboard::PhysicalHeight - 1 - point.x;
        if (cydboard::logicalTouch(px, py, x, y)) return true;
    }
    return false;
}

void cydBoardEnd() {
    ready = false;
    presented = false;
    digitalWrite(45, LOW);
    Wire.end();
    if (previousFrame) heap_caps_free(previousFrame);
    previousFrame = nullptr;
    tft.deleteSprite();
}
#endif // CYD_FREENOVE
