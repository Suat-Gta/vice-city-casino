// Drawing helpers. Everything is measured in window heights: y from 0 (top) to 1, x from the middle of the window
// (negative is left). So the screens look the same on every window shape.
#pragma once
#include <cmath>
#include "main.h"

namespace ui {

inline float g_aspect = 16.0f / 9.0f;

inline void measureWindow() {  // keeps the last shape while another program is in front
    const HWND window = GetForegroundWindow();
    DWORD process = 0;
    if (!window) return;
    GetWindowThreadProcessId(window, &process);
    RECT r{};
    if (process == GetCurrentProcessId() && GetClientRect(window, &r) && r.right > 200 && r.bottom > 200)
        g_aspect = static_cast<float>(r.right) / static_cast<float>(r.bottom);
}
inline float sx(float x) { return 0.5f + x / g_aspect; }

inline void rect(float x, float y, float w, float h, uint32_t c) { drawRect(sx(x), y, w / g_aspect, h, c); }
inline void frame(float x, float y, float w, float h, float t, uint32_t c) {
    rect(x, y, w, t, c);
    rect(x, y + h - t, w, t, c);
    rect(x, y + t, t, h - 2 * t, c);
    rect(x + w - t, y + t, t, h - 2 * t, c);
}
enum Align { LEFT, CENTRE, RIGHT };
inline void text(const char* s, float x, float y, float size, uint32_t c, Align a = LEFT) { drawText(s, sx(x), y, size, c, a); }
inline void line(float x1, float y1, float x2, float y2, float w, uint32_t c) { drawLine(sx(x1), y1, sx(x2), y2, w, c); }
inline void poly(const float* xy, int n, uint32_t c) {
    float p[128];
    if (n < 3 || n > 64) return;
    for (int i = 0; i < n; ++i) {
        p[i * 2] = sx(xy[i * 2]);
        p[i * 2 + 1] = xy[i * 2 + 1];
    }
    drawPoly(p, n, c);
}
inline void ellipse(float cx, float cy, float rx, float ry, uint32_t c) {
    float p[56];
    for (int i = 0; i < 28; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / 28;
        p[i * 2] = cx + rx * std::cos(a);
        p[i * 2 + 1] = cy + ry * std::sin(a);
    }
    poly(p, 28, c);
}
inline void circle(float cx, float cy, float r, uint32_t c) { ellipse(cx, cy, r, r, c); }

constexpr uint32_t kWhite = 0xF4F1E8FF, kDim = 0xB9B4A6FF, kGold = 0xF2C14EFF, kRed = 0xC8323CFF, kBlack = 0x17181CFF,
                   kGreen = 0x1F8A53FF, kFelt = 0x0F4D36FF, kPanel = 0x101417F2, kLine = 0x3A4147FF, kInk = 0x1B1D22FF;

}  // namespace ui
