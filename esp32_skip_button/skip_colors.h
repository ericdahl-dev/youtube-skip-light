#ifndef SKIP_COLORS_H
#define SKIP_COLORS_H

// Pure color logic, free of Arduino and LovyanGFX so it can be tested on the
// host (test/run.sh). Colors from the web page are 0xRRGGBB.

#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum PanelOrder { PANEL_RGB = 0, PANEL_BGR = 1 };

// Factory screen colors, in the order display_set_colors() takes them:
// skip bg, skip fg, back bg, back fg. NVS overrides them; /colors resets to them.
static const uint32_t DEFAULT_SCREEN_COLORS[4] = {0x00FF00, 0x000000, 0xFF0000, 0xFFFFFF};

// Status message and text colors on the screen.
static const uint32_t COLOR_UPDATING = 0xFF00FF;    // magenta
static const uint32_t COLOR_CONNECTING = 0x0000FF;  // blue
static const uint32_t COLOR_WIFI_LOST = 0xFF0000;   // red
static const uint32_t COLOR_GRAY = 0x7F7F7F;        // status lines
static const uint32_t COLOR_DIM_GRAY = 0x3F3F3F;    // "no ad"

// 0xRRGGBB -> RGB565 as the panel expects it.
static inline uint16_t rgb888_to_565(uint32_t rgb, int order) {
  uint32_t r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
  if (order == PANEL_BGR) {
    uint32_t t = r; r = b; b = t;
  }
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// Exactly "#rrggbb" (either case) -> 0xRRGGBB. Anything else returns false and
// leaves *out untouched. This is the trust boundary for /colors.
static inline bool parse_hex_color(const char *s, uint32_t *out) {
  if (strlen(s) != 7 || s[0] != '#') return false;
  for (int i = 1; i < 7; i++) {
    if (!isxdigit((unsigned char)s[i])) return false;
  }
  *out = (uint32_t)strtoul(s + 1, NULL, 16);
  return true;
}

#endif  // SKIP_COLORS_H
