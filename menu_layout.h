// SPDX-License-Identifier: MIT
// Freenove menu geometry. Rendering and touch use the same rectangles.
#pragma once
namespace cydmenu {
struct Rect {
    int x, y, w, h;
    bool contains(int px, int py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};
constexpr int HeaderHeight = 34;
constexpr Rect Launcher{228, 4, 84, 26};
constexpr int Columns = 5, IconSize = 56, Spacing = 8;
constexpr int StartX = 4, StartY = 44, RowStep = 88;
constexpr int LabelGap = 4, LabelHeight = 16, LabelFont = 2;
constexpr int StatusTop = 220, StatusY = 224;
inline Rect icon(int index) {
    return {StartX + (index % Columns) * (IconSize + Spacing),
            StartY + (index / Columns) * RowStep, IconSize, IconSize};
}
inline Rect target(int index) {
    auto result = icon(index);
    result.h += LabelGap + LabelHeight;
    return result;
}
inline int modeAt(int x, int y, int count) {
    for (int i = 0; i < count; ++i)
        if (target(i).contains(x, y)) return i;
    return -1;
}
} // namespace cydmenu
