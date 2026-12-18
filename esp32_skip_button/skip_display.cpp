#include "skip_display.h"

#ifdef HAS_TOUCH_DISPLAY

#include <Arduino.h>
#include <Wire.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include "axs5106l.h"
#include "button_state.h"
#include "skip_colors.h"

// ---- Panel -----------------------------------------------------------------
// Waveshare ESP32-S3-Touch-LCD-1.47. The panel controller is a JD9853, but it
// takes the ST7789 command set, so LovyanGFX's Panel_ST7789 drives it directly.
// Waveshare's own JD9853 init was tried and reverted: it made in-between
// shades distinct but washed yellow out to near-white, which looked worse.
//
// 172x320 visible inside 240x320 of controller RAM, hence offset_x = 34. Get
// that offset wrong and everything renders shifted with a color band down one
// edge. Backlight is driven as a plain GPIO — Light_PWM/LEDC did not reliably
// drive it in a full build.
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel;
  lgfx::Bus_SPI _bus;

public:
  LGFX() {
    {
      auto c = _bus.config();
      c.spi_host = SPI2_HOST;
      c.spi_mode = 0;
      c.freq_write = 40000000;
      c.freq_read = 16000000;
      c.pin_sclk = 38;
      c.pin_mosi = 39;
      c.pin_miso = -1;
      c.pin_dc = 45;
      c.dma_channel = SPI_DMA_CH_AUTO;
      _bus.config(c);
      _panel.setBus(&_bus);
    }
    {
      auto c = _panel.config();
      c.pin_cs = 21;
      c.pin_rst = 40;
      c.pin_busy = -1;
      c.memory_width = 240;
      c.memory_height = 320;
      c.panel_width = 172;
      c.panel_height = 320;
      c.offset_x = 34;
      c.offset_y = 0;
      c.invert = false;
      c.rgb_order = false;
      _panel.config(c);
    }
    setPanel(&_panel);
  }
};

#define TP_SDA 42
#define TP_SCL 41
#define TP_RST 47
#define LCD_BL 46

static LGFX s_lcd;

// Repaint only on change: a full fillScreen on every 300 ms tick would flicker.
static int s_lastMode = -1;
static char s_lastStatus[40] = {0};

// 0xRRGGBB, set from the web page via display_set_colors().
static uint32_t s_skipBg = DEFAULT_SCREEN_COLORS[0], s_skipFg = DEFAULT_SCREEN_COLORS[1];
static uint32_t s_backBg = DEFAULT_SCREEN_COLORS[2], s_backFg = DEFAULT_SCREEN_COLORS[3];

// Channel order of the glass. Check with /testpattern: if the bar labeled R
// shows blue, set PANEL_BGR. Every user color goes through rgb565() below.
static const int PANEL_ORDER = PANEL_RGB;

static uint16_t rgb565(uint32_t rgb) {
  return rgb888_to_565(rgb, PANEL_ORDER);
}

// While a test pattern is up, display_render() leaves the screen alone.
static unsigned long s_holdUntil = 0;

// Rows: red, green, blue, then red added to full green. Columns: 0/25/50/75/100%.
// On a correctly tuned panel every cell in a row looks different.
void display_test_pattern(void) {
  static const uint32_t rows[4][2] = {  // {per-step channel, fixed base}
      {0x010000, 0}, {0x000100, 0}, {0x000001, 0}, {0x010000, 0x00FF00}};
  static const uint8_t steps[5] = {0x00, 0x40, 0x80, 0xC0, 0xFF};
  const int cw = s_lcd.width() / 5, rh = s_lcd.height() / 4;
  for (int r = 0; r < 4; r++) {
    for (int c = 0; c < 5; c++) {
      uint32_t rgb = rows[r][1] | rows[r][0] * steps[c];
      s_lcd.fillRect(c * cw, r * rh, cw, rh, rgb565(rgb));
    }
  }
  s_holdUntil = millis() + 15000;
  s_lastMode = -1;  // repaint the real screen once the hold ends
}

void display_set_colors(uint32_t skip_bg, uint32_t skip_fg, uint32_t back_bg, uint32_t back_fg) {
  s_skipBg = skip_bg;
  s_skipFg = skip_fg;
  s_backBg = back_bg;
  s_backFg = back_fg;
  s_lastMode = -1;
}

static bool s_fingerDown = false;

// Bench-observable counters, surfaced on the HTTP status page so touch health
// can be checked without a serial cable.
static uint32_t s_touch_presses = 0;  // taps actually registered
static uint32_t s_touch_zeros = 0;    // phantom zeros caught mid-contact and ignored

// The AXS5106L intermittently returns a fully SUCCESSFUL read reporting zero
// touch points while a finger is on the glass. A read that lost the finger to
// one of these must be re-checked, not believed. Three back-to-back reads on a
// 400 kHz bus cost well under a millisecond.
#define TOUCH_CONFIRM 3

static void backlight_on(void) {
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, HIGH);
}

static bool axs_read(axs_touch_t *t) {
  Wire.beginTransmission(AXS5106L_I2C_ADDR);
  Wire.write(AXS5106L_TOUCH_REG);
  if (Wire.endTransmission(true) != 0) return false;  // STOP, then a fresh read
  uint8_t buf[AXS5106L_REPORT_LEN];
  int n = Wire.requestFrom((int)AXS5106L_I2C_ADDR, (int)AXS5106L_REPORT_LEN);
  if (n < AXS5106L_REPORT_LEN) return false;
  for (int i = 0; i < AXS5106L_REPORT_LEN; i++) buf[i] = Wire.read();
  return axs5106l_parse(buf, sizeof(buf), t) == 0;
}

// Centre a string horizontally at the given text size.
static void center_text(const char *s, int y, int size) {
  s_lcd.setTextSize(size);
  int w = s_lcd.textWidth(s);
  s_lcd.setCursor((s_lcd.width() - w) / 2, y);
  s_lcd.print(s);
}

void display_begin(void) {
  s_lcd.init();
  // Landscape: 320x172 instead of 172x320. The panel's validated orientation is
  // rotation 4 (the mirrored set); +1 turns it 90 degrees, which buys roughly
  // 3x the glyph size for "SKIP" since width is now the long axis.
  s_lcd.setRotation(5);
  backlight_on();

  s_lcd.fillScreen(TFT_BLACK);
  s_lcd.setTextColor(TFT_WHITE, TFT_BLACK);
  center_text("SKIP LIGHT", 55, 4);
  s_lcd.setTextColor(rgb565(COLOR_GRAY), TFT_BLACK);
  center_text("booting...", 110, 2);

  pinMode(TP_RST, OUTPUT);
  digitalWrite(TP_RST, LOW);
  delay(20);
  digitalWrite(TP_RST, HIGH);
  delay(80);
  Wire.begin(TP_SDA, TP_SCL);
  Wire.setClock(400000);

  Serial.printf("display: up (%dx%d)\n", (int)s_lcd.width(), (int)s_lcd.height());
}

void display_message(const char *line1, const char *line2, uint32_t rgb) {
  s_lastMode = -1;  // force a repaint next time state is rendered
  const int h = s_lcd.height();
  s_lcd.fillScreen(TFT_BLACK);
  s_lcd.setTextColor(rgb565(rgb), TFT_BLACK);
  center_text(line1, h / 2 - 40, 5);
  if (line2 && *line2) {
    s_lcd.setTextColor(rgb565(COLOR_GRAY), TFT_BLACK);
    center_text(line2, h / 2 + 15, 2);
  }
}

void display_render(int mode, const char *status) {
  if (s_holdUntil) {
    if ((long)(millis() - s_holdUntil) < 0) return;
    s_holdUntil = 0;
  }
  if (mode == s_lastMode && status && strncmp(status, s_lastStatus, sizeof(s_lastStatus) - 1) == 0) {
    return;  // nothing changed
  }
  s_lastMode = mode;
  if (status) {
    strncpy(s_lastStatus, status, sizeof(s_lastStatus) - 1);
    s_lastStatus[sizeof(s_lastStatus) - 1] = '\0';
  }

  const int h = s_lcd.height();
  // uint16_t on purpose: LovyanGFX reads a 32-bit color as RGB888, so an
  // RGB565 value held in a long paints the wrong channels (red shows green).
  uint16_t bg = TFT_BLACK;
  uint16_t fg = rgb565(COLOR_GRAY);  // status line; armed screens use their own text color

  if (mode == MODE_SKIP) {
    // Solid field (green/black by default) — readable across a room and unmistakable.
    // Size 8 = 48x64 px glyphs, so "SKIP" is 192 px of the 320 px width.
    bg = rgb565(s_skipBg);
    s_lcd.fillScreen(bg);
    fg = rgb565(s_skipFg);
    s_lcd.setTextColor(fg, bg);
    center_text("SKIP", h / 2 - 55, 8);
    center_text("tap to skip", h / 2 + 25, 2);
  } else if (mode == MODE_BACK) {
    // Same treatment SKIP gets (red/white by default), so the two armed states
    // read as siblings and the color alone tells you which one you are in.
    bg = rgb565(s_backBg);
    s_lcd.fillScreen(bg);
    fg = rgb565(s_backFg);
    s_lcd.setTextColor(fg, bg);
    center_text("BACK", h / 2 - 55, 8);
    center_text("tap for prev video", h / 2 + 25, 2);
  } else {
    s_lcd.fillScreen(bg);
    s_lcd.setTextColor(rgb565(COLOR_DIM_GRAY), bg);
    center_text("no ad", h / 2 - 28, 4);
  }

  if (status && *status) {
    s_lcd.setTextColor(fg, bg);  // fixed gray vanished on some user backgrounds
    // Size 2 (12x16 px): size 1 was ~1 mm tall on this panel and went unnoticed.
    center_text(status, h - 26, 2);
  }
}

uint32_t display_touch_presses(void) { return s_touch_presses; }
uint32_t display_touch_zeros(void) { return s_touch_zeros; }

bool display_touched(void) {
  axs_touch_t t;
  bool touched = axs_read(&t) && t.points_len > 0;

  // Phantom-zero mitigation. Touches are trustworthy; zeros are not. So if this
  // read shows no finger, re-read a few times before concluding the glass is
  // clear — otherwise a quick tap whose sample happened to land on a phantom
  // zero is silently dropped, and you have to tap again. An I2C failure (read
  // returns false) is left alone: don't invent a touch, and don't update the
  // held state on a failed read.
  for (int i = 0; i < TOUCH_CONFIRM && !touched; i++) {
    axs_touch_t r;
    if (axs_read(&r) && r.points_len > 0) {
      touched = true;
      s_touch_zeros++;  // first read lied; a finger was there all along
    }
  }

  const bool edge = touched && !s_fingerDown;  // rising edge only: one tap, one press
  s_fingerDown = touched;
  if (edge) s_touch_presses++;
  return edge;
}

#endif  // HAS_TOUCH_DISPLAY
