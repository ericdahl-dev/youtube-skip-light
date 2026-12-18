// Indicator adapter for the Waveshare touch LCD: the screen IS the indicator
// and the touch panel IS the button. Thin over skip_display.
#include "indicator.h"

#ifdef HAS_TOUCH_DISPLAY

#include "skip_colors.h"
#include "skip_display.h"

void indicator_begin(void) { display_begin(); }

void indicator_show_mode(int mode, const char *status) { display_render(mode, status); }

void indicator_connecting(const char *ssid) { display_message("WiFi", ssid, COLOR_CONNECTING); }

void indicator_wifi_lost(void) { display_message("WiFi", "reconnecting", COLOR_WIFI_LOST); }

void indicator_updating(void) { display_message("UPDATE", "receiving...", COLOR_UPDATING); }

// The screen never showed OTA failures; the next mode change repaints it.
void indicator_update_failed(void) {}

bool indicator_touched(void) { return display_touched(); }

#endif  // HAS_TOUCH_DISPLAY
