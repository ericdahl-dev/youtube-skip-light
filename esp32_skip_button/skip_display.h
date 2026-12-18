#ifndef SKIP_DISPLAY_H
#define SKIP_DISPLAY_H

// 1.47" LCD + capacitive touch for the Waveshare ESP32-S3-Touch-LCD-1.47.
//
// Compiled only when HAS_TOUCH_DISPLAY is defined, so the screenless boards
// (QT Py, Super Mini) never pull in LovyanGFX. Build with:
//   --build-property compiler.cpp.extra_flags=-DHAS_TOUCH_DISPLAY
//
// Panel and touch pin config come from a known-good, validated-on-glass setup:
// JD9853 panel driven through LovyanGFX's ST7789 driver (compatible command
// set), AXS5106L touch over I2C at 0x63.

#include <stdbool.h>
#include <stdint.h>

// Panel + touch init, and paints the boot screen. Call early in setup().
void display_begin(void);

// Repaint for the current state. Cheap to call repeatedly — it only redraws
// when something actually changed.
//
// mode is MODE_IDLE/MODE_SKIP/MODE_BACK from button_state.h, passed as an int
// like everywhere else (see the hoisting note there).
void display_render(int mode, const char *status);

// Background and text colors for the skip and back screens, as 0xRRGGBB.
// Forces a repaint on the next display_render().
void display_set_colors(uint32_t skip_bg, uint32_t skip_fg, uint32_t back_bg, uint32_t back_fg);

// Color ramp grid (see skip_display.cpp), held for 15 s. Lets a human check
// channel order and that in-between levels render distinctly.
void display_test_pattern(void);

// Full-screen message, for states with no skip involved (connecting, OTA).
// color is 0xRRGGBB, converted like every other color so PANEL_ORDER applies.
void display_message(const char *line1, const char *line2, uint32_t color);

// True once per new finger-down. Returns false while a finger stays down, so
// one tap is one press.
bool display_touched(void);

// Bench counters for touch health, exposed on the HTTP status page.
// presses = taps registered; zeros = phantom no-touch reads caught and ignored.
uint32_t display_touch_presses(void);
uint32_t display_touch_zeros(void);

#endif  // SKIP_DISPLAY_H
