#ifndef BUTTON_STATE_H
#define BUTTON_STATE_H

// Mode and press rules, free of Arduino so they can be tested on the host
// (test/run.sh). The sketch is a thin adapter: it feeds in HTTP requests, pin
// levels and millis(), and reads decisions back out.

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// What the button will do if it is pressed right now.
//
// The firmware deliberately knows nothing about what these MEAN. It needs a
// mode only to pick a color and to decide whether a press is worth queueing.
// The extension is the only thing that can see the page, so it decides what an
// arriving press actually does — which is why adding a mode later costs no
// firmware change at all.
enum ButtonMode {
  MODE_IDLE = 0,  // nothing to act on; presses are dropped
  MODE_SKIP = 1,  // ad on screen with a live Skip button
  MODE_BACK = 2,  // a watch page, no ad: the press navigates back
};

// Modes are held and passed as int, not ButtonMode. The .ino preprocessor
// hoists generated prototypes above the sketch's own declarations, so an
// enum-typed parameter in the sketch fails to compile. The constants above
// still give every assignment and comparison a name.
// The protocol names the extension sends to /mode and reads back.
static inline const char *button_mode_name(int mode) {
  switch (mode) {
    case MODE_SKIP: return "skip";
    case MODE_BACK: return "back";
    default:        return "idle";
  }
}

// Inverse of button_mode_name(). Anything unrecognized means idle, so a newer
// extension sending a mode this firmware lacks gets a dark light, not a guess.
static inline int button_mode_parse(const char *name) {
  if (strcmp(name, "skip") == 0) return MODE_SKIP;
  if (strcmp(name, "back") == 0) return MODE_BACK;
  return MODE_IDLE;
}

// Physical buttons the sketch debounces: BOOT and the optional external one.
#define BUTTON_COUNT 2
#define BUTTON_DEBOUNCE_MS 50

typedef struct {
  uint32_t last_change;  // ms; compared by subtraction, so wraparound is safe
  int last_level;
  int stable_level;
} button_debounce_t;

typedef struct {
  int mode;
  bool pending;  // a press queued for the extension's next /poll
  button_debounce_t buttons[BUTTON_COUNT];
} button_state_t;

static inline void button_state_init(button_state_t *s) {
  s->mode = MODE_IDLE;
  s->pending = false;
  for (int i = 0; i < BUTTON_COUNT; i++) {
    s->buttons[i].last_change = 0;
    s->buttons[i].last_level = 1;  // released: INPUT_PULLUP idles high
    s->buttons[i].stable_level = 1;
  }
}

// Returns true if the mode actually changed. Any change drops a queued press:
// it was aimed at whatever was on screen a moment ago, and acting on it now
// would fire at the wrong target. Re-reporting the same mode keeps it.
static inline bool button_set_mode(button_state_t *s, int mode) {
  if (mode == s->mode) return false;
  s->mode = mode;
  s->pending = false;
  return true;
}

// Queue a press. Returns false (and queues nothing) while idle.
static inline bool button_press(button_state_t *s) {
  if (s->mode == MODE_IDLE) return false;
  s->pending = true;
  return true;
}

// True at most once per queued press.
static inline bool button_take_press(button_state_t *s) {
  bool was = s->pending;
  s->pending = false;
  return was;
}

// Feed one raw pin level per loop. True once on each debounced press, i.e. the
// level has held low (active-low, INPUT_PULLUP) for MORE than the window.
// Says nothing about the mode; pass the edge to button_press() for that.
static inline bool button_debounce(button_state_t *s, int idx, int level, uint32_t now_ms) {
  if (idx < 0 || idx >= BUTTON_COUNT) return false;
  button_debounce_t *b = &s->buttons[idx];
  if (level != b->last_level) b->last_change = now_ms;
  b->last_level = level;
  if ((uint32_t)(now_ms - b->last_change) <= BUTTON_DEBOUNCE_MS) return false;
  if (level == b->stable_level) return false;
  b->stable_level = level;
  return level == 0;
}

#endif  // BUTTON_STATE_H
