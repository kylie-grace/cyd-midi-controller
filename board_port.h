// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

// Preserve the original ten modes' logical geometry and hit regions. Display
// pixel edges use ceiling division, matching the inverse floor touch mapping.
namespace cydboard {
constexpr int LogicalWidth = 320, LogicalHeight = 240;
constexpr int PhysicalWidth = 480, PhysicalHeight = 320;
inline int physicalX(int edge) { return (edge * PhysicalWidth + LogicalWidth - 1) / LogicalWidth; }
inline int physicalY(int edge) { return (edge * PhysicalHeight + LogicalHeight - 1) / LogicalHeight; }
inline bool logicalTouch(int px, int py, int &x, int &y) {
    x = y = -1;
    if (px < 0 || px >= PhysicalWidth || py < 0 || py >= PhysicalHeight) return false;
    x = px * LogicalWidth / PhysicalWidth;
    y = py * LogicalHeight / PhysicalHeight;
    return true;
}
struct Span {
    int first = 0, end = 0; // half-open logical pixel span
    bool empty() const { return first == end; }
};
inline Span changedSpan(const uint16_t *current, const uint16_t *previous, int width, bool force) {
    if (width <= 0) return {};
    if (force) return {0, width};
    int first = 0;
    while (first < width && current[first] == previous[first]) ++first;
    if (first == width) return {};
    int end = width;
    while (end > first + 1 && current[end - 1] == previous[end - 1]) --end;
    return {first, end};
}
} // namespace cydboard

#if defined(CYD_FREENOVE) && !defined(CYD_MENU_HOST_TEST)
#include <TFT_eSPI.h>

// TFT_eSprite provides the same primitive/text interface used by every mode.
// Explicit fillScreen redirection avoids calling the physical base display.
class CydDisplay : public TFT_eSprite {
public:
    CydDisplay();
    void fillScreen(uint32_t color) { fillSprite(color); }
};

bool cydBoardBegin();
void cydPresent();
bool cydReadTouch(int &x, int &y);
void cydBoardEnd();
#else
inline void cydPresent() {}
#endif
