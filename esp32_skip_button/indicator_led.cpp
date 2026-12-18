// Indicator adapter for screenless boards: one onboard RGB pixel.
//
// LED colors:
//   off        = idle, nothing to act on
//   green      = Skip is available, press the button
//   blue       = back mode: a press goes back a video, OR (before any mode is
//                set) still connecting to WiFi. They cannot overlap: no mode
//                arrives until the network is up.
//   red        = WiFi lost, or an OTA update failed
//   purple     = OTA update in progress
#include "indicator.h"

#ifndef HAS_TOUCH_DISPLAY

// First: pins_arduino.h (via Arduino.h) defines PIN_NEOPIXEL and
// NEOPIXEL_POWER. Test them before it and the QT Py silently gets GPIO 48.
#include <Arduino.h>
#include "button_state.h"

#ifdef PIN_NEOPIXEL
  #define LED_DATA_PIN PIN_NEOPIXEL  // Adafruit variants (QT Py)
#else
  #define LED_DATA_PIN 48  // generic ESP32-S3 dev boards (Super Mini)
#endif

// Onboard pixels are bright; this is easily visible indoors and gentle on a
// battery. Raise it if the light needs to catch your eye across a room.
static const uint8_t LED_BRIGHTNESS = 20;

static void setLed(uint8_t r, uint8_t g, uint8_t b) {
  rgbLedWrite(LED_DATA_PIN, r, g, b);
}

void indicator_begin(void) {
#ifdef NEOPIXEL_POWER
  // The QT Py gates the NeoPixel's supply behind a separate pin. Without this
  // the LED stays dark no matter what you write to the data pin.
  pinMode(NEOPIXEL_POWER, OUTPUT);
  digitalWrite(NEOPIXEL_POWER, NEOPIXEL_POWER_ON);
#endif
  setLed(0, 0, 0);
}

void indicator_show_mode(int mode, const char *status) {
  (void)status;  // no room for text on a pixel
  switch (mode) {
    case MODE_SKIP:
      setLed(0, LED_BRIGHTNESS, 0);  // green — the urgent one
      break;
    case MODE_BACK:
      // Blue, matching the blue field the touch board shows, so the two kinds
      // of board describe the same state the same way.
      //
      // NOTE: indicator_connecting() also shows blue. The two never overlap in
      // practice — no mode is set until WiFi is up — but if a steady blue is
      // ever ambiguous to you, change the connecting color, not this one.
      setLed(0, 0, LED_BRIGHTNESS);
      break;
    default:
      setLed(0, 0, 0);
      break;
  }
}

void indicator_connecting(const char *ssid) {
  (void)ssid;
  setLed(0, 0, LED_BRIGHTNESS);  // blue
}

void indicator_wifi_lost(void) { setLed(LED_BRIGHTNESS, 0, 0); }  // red

void indicator_updating(void) { setLed(LED_BRIGHTNESS, 0, LED_BRIGHTNESS); }  // purple

void indicator_update_failed(void) { setLed(LED_BRIGHTNESS, 0, 0); }  // red

bool indicator_touched(void) { return false; }  // no touch panel

#endif  // !HAS_TOUCH_DISPLAY
