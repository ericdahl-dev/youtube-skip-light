#ifndef INDICATOR_H
#define INDICATOR_H

// What the board shows, not how. Two adapters implement this interface and
// exactly one is compiled in:
//   indicator_screen.cpp  Waveshare touch LCD (HAS_TOUCH_DISPLAY)
//   indicator_led.cpp     onboard RGB pixel (QT Py, Super Mini)
// so the sketch never asks which board it is on to tell the user something.

#include <stdbool.h>

// Power up the indicator and show the boot state. Call early in setup().
void indicator_begin(void);

// The button's current mode (MODE_* from button_state.h), plus a short status
// line (IP or "wifi down") that boards with room for text show.
void indicator_show_mode(int mode, const char *status);

void indicator_connecting(const char *ssid);
void indicator_wifi_lost(void);
void indicator_updating(void);       // OTA receiving
void indicator_update_failed(void);  // OTA error

// True once per new tap on boards whose indicator is also a button. Call every
// loop regardless of mode so finger-down edges are tracked.
bool indicator_touched(void);

#endif  // INDICATOR_H
