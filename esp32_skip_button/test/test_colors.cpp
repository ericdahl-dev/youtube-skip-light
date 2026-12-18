// Host tests for the color logic in skip_colors.h. Run with ./test/run.sh.
#include <cstdio>
#include "../skip_colors.h"

static int failures = 0;
#define CHECK_EQ(actual, expected)                                              \
  do {                                                                          \
    unsigned long a_ = (unsigned long)(actual), e_ = (unsigned long)(expected); \
    if (a_ != e_) {                                                             \
      printf("FAIL %s:%d  %s = 0x%lX, want 0x%lX\n", __FILE__, __LINE__,       \
             #actual, a_, e_);                                                  \
      failures++;                                                               \
    }                                                                           \
  } while (0)

static void primaries_land_in_their_rgb565_channels() {
  CHECK_EQ(rgb888_to_565(0xFF0000, PANEL_RGB), 0xF800);
  CHECK_EQ(rgb888_to_565(0x00FF00, PANEL_RGB), 0x07E0);
  CHECK_EQ(rgb888_to_565(0x0000FF, PANEL_RGB), 0x001F);
}

static void bgr_panel_swaps_red_and_blue_but_not_green() {
  CHECK_EQ(rgb888_to_565(0xFF0000, PANEL_BGR), 0x001F);
  CHECK_EQ(rgb888_to_565(0x0000FF, PANEL_BGR), 0xF800);
  CHECK_EQ(rgb888_to_565(0x00FF00, PANEL_BGR), 0x07E0);
}

static void web_colors_must_be_hash_plus_six_hex_digits() {
  uint32_t c = 0;
  CHECK_EQ(parse_hex_color("#00ff00", &c), true);
  CHECK_EQ(c, 0x00FF00);
  CHECK_EQ(parse_hex_color("#B31919", &c), true);
  CHECK_EQ(c, 0xB31919);

  const char *bad[] = {"zzz", "#00ff0g", "00ff00", "#00ff000", "#00ff0", "", "# 0ff00", "#-0ff00"};
  for (const char *s : bad) {
    c = 0x123456;
    if (parse_hex_color(s, &c)) {
      printf("FAIL accepted bad color \"%s\"\n", s);
      failures++;
    }
    CHECK_EQ(c, 0x123456);  // rejected input leaves the output alone
  }
}

static void neutrals_look_the_same_in_either_order() {
  for (int order = PANEL_RGB; order <= PANEL_BGR; order++) {
    CHECK_EQ(rgb888_to_565(0x000000, order), 0x0000);
    CHECK_EQ(rgb888_to_565(0xFFFFFF, order), 0xFFFF);
    CHECK_EQ(rgb888_to_565(0x808080, order), 0x8410);
  }
}

// Reported on the glass: #80ff00 looked identical to #00ff00.
static void half_red_on_green_stays_distinct_from_pure_green() {
  CHECK_EQ(rgb888_to_565(0x80FF00, PANEL_RGB), 0x87E0);
  CHECK_EQ(rgb888_to_565(0x00FF00, PANEL_RGB), 0x07E0);
}

// Status colors used to be RGB565 literals that skipped PANEL_ORDER. As
// 0xRRGGBB they go through rgb565(); on the RGB glass they must not change.
static void status_colors_keep_their_old_rgb565_values() {
  CHECK_EQ(rgb888_to_565(COLOR_UPDATING, PANEL_RGB), 0xF81F);
  CHECK_EQ(rgb888_to_565(COLOR_CONNECTING, PANEL_RGB), 0x001F);
  CHECK_EQ(rgb888_to_565(COLOR_WIFI_LOST, PANEL_RGB), 0xF800);
  CHECK_EQ(rgb888_to_565(COLOR_GRAY, PANEL_RGB), 0x7BEF);
  CHECK_EQ(rgb888_to_565(COLOR_DIM_GRAY, PANEL_RGB), 0x39E7);
}

int main() {
  status_colors_keep_their_old_rgb565_values();
  half_red_on_green_stays_distinct_from_pure_green();
  neutrals_look_the_same_in_either_order();
  primaries_land_in_their_rgb565_channels();
  bgr_panel_swaps_red_and_blue_but_not_green();
  web_colors_must_be_hash_plus_six_hex_digits();
  if (failures) {
    printf("%d failure(s)\n", failures);
    return 1;
  }
  printf("all color tests passed\n");
  return 0;
}
