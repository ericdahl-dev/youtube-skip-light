// Host tests for the mode and press rules in button_state.h. Run with ./test/run.sh.
#include <cstdio>
#include "../button_state.h"

static int failures = 0;
#define CHECK_EQ(actual, expected)                                             \
  do {                                                                         \
    long a_ = (long)(actual), e_ = (long)(expected);                           \
    if (a_ != e_) {                                                            \
      printf("FAIL %s:%d  %s = %ld, want %ld\n", __FILE__, __LINE__, #actual, \
             a_, e_);                                                          \
      failures++;                                                              \
    }                                                                          \
  } while (0)

static void presses_are_dropped_while_idle() {
  button_state_t s;
  button_state_init(&s);
  CHECK_EQ(s.mode, MODE_IDLE);
  CHECK_EQ(button_press(&s), false);
  CHECK_EQ(button_take_press(&s), false);
}

static void a_press_is_taken_exactly_once() {
  button_state_t s;
  button_state_init(&s);
  button_set_mode(&s, MODE_SKIP);
  CHECK_EQ(button_press(&s), true);
  CHECK_EQ(button_take_press(&s), true);
  CHECK_EQ(button_take_press(&s), false);
}

static void set_mode_reports_only_real_changes() {
  button_state_t s;
  button_state_init(&s);
  CHECK_EQ(button_set_mode(&s, MODE_IDLE), false);
  CHECK_EQ(button_set_mode(&s, MODE_BACK), true);
  CHECK_EQ(s.mode, MODE_BACK);
  CHECK_EQ(button_set_mode(&s, MODE_BACK), false);
}

// Bug on the board: a press queued on SKIP survived a switch to BACK, so the
// extension collected it and went back a video instead of skipping an ad.
static void any_mode_change_drops_a_queued_press() {
  const int modes[] = {MODE_IDLE, MODE_SKIP, MODE_BACK};
  for (int from : modes) {
    for (int to : modes) {
      if (from == MODE_IDLE || from == to) continue;
      button_state_t s;
      button_state_init(&s);
      button_set_mode(&s, from);
      button_press(&s);
      button_set_mode(&s, to);
      if (button_take_press(&s)) {
        printf("FAIL press queued on %s survived switch to %s\n",
               button_mode_name(from), button_mode_name(to));
        failures++;
      }
    }
  }
}

static void reasserting_the_same_mode_keeps_the_press() {
  button_state_t s;
  button_state_init(&s);
  button_set_mode(&s, MODE_SKIP);
  button_press(&s);
  button_set_mode(&s, MODE_SKIP);  // the extension re-reports every tick
  CHECK_EQ(button_take_press(&s), true);
}

static void mode_names_round_trip_and_unknown_means_idle() {
  const int modes[] = {MODE_IDLE, MODE_SKIP, MODE_BACK};
  for (int m : modes) CHECK_EQ(button_mode_parse(button_mode_name(m)), m);
  CHECK_EQ(button_mode_parse("SKIP"), MODE_IDLE);  // exact match only
  CHECK_EQ(button_mode_parse(""), MODE_IDLE);
  CHECK_EQ(button_mode_parse("skipx"), MODE_IDLE);
}

// Levels as digitalRead() gives them with INPUT_PULLUP: held = 0, released = 1.
static const int HELD = 0, RELEASED = 1;

static void a_press_must_hold_steady_for_more_than_the_debounce_window() {
  button_state_t s;
  button_state_init(&s);
  CHECK_EQ(button_debounce(&s, 0, HELD, 1000), false);
  CHECK_EQ(button_debounce(&s, 0, HELD, 1000 + BUTTON_DEBOUNCE_MS), false);
  CHECK_EQ(button_debounce(&s, 0, HELD, 1001 + BUTTON_DEBOUNCE_MS), true);
}

static void holding_the_button_fires_once() {
  button_state_t s;
  button_state_init(&s);
  int edges = 0;
  for (uint32_t t = 1000; t < 5000; t += 10) edges += button_debounce(&s, 0, HELD, t);
  CHECK_EQ(edges, 1);
}

static void contact_bounce_restarts_the_window() {
  button_state_t s;
  button_state_init(&s);
  button_debounce(&s, 0, HELD, 1000);
  button_debounce(&s, 0, RELEASED, 1010);
  button_debounce(&s, 0, HELD, 1020);
  CHECK_EQ(button_debounce(&s, 0, HELD, 1060), false);  // 40 ms since the last bounce
  CHECK_EQ(button_debounce(&s, 0, HELD, 1021 + BUTTON_DEBOUNCE_MS), true);
}

static void release_is_not_a_press_and_the_next_press_fires_again() {
  button_state_t s;
  button_state_init(&s);
  button_debounce(&s, 0, HELD, 1000);
  CHECK_EQ(button_debounce(&s, 0, HELD, 1100), true);
  button_debounce(&s, 0, RELEASED, 2000);
  CHECK_EQ(button_debounce(&s, 0, RELEASED, 2100), false);
  button_debounce(&s, 0, HELD, 3000);
  CHECK_EQ(button_debounce(&s, 0, HELD, 3100), true);
}

// millis() wraps after ~49.7 days of uptime.
static void debounce_survives_millis_wraparound() {
  button_state_t s;
  button_state_init(&s);
  const uint32_t t0 = 0xFFFFFFF0u;
  button_debounce(&s, 0, HELD, t0);
  CHECK_EQ(button_debounce(&s, 0, HELD, t0 + BUTTON_DEBOUNCE_MS), false);
  CHECK_EQ(button_debounce(&s, 0, HELD, t0 + BUTTON_DEBOUNCE_MS + 1), true);
}

static void buttons_debounce_independently() {
  button_state_t s;
  button_state_init(&s);
  button_debounce(&s, 0, HELD, 1000);
  button_debounce(&s, 1, RELEASED, 1000);
  button_debounce(&s, 1, HELD, 1040);  // second button goes down later
  CHECK_EQ(button_debounce(&s, 0, HELD, 1060), true);
  CHECK_EQ(button_debounce(&s, 1, HELD, 1060), false);
  CHECK_EQ(button_debounce(&s, 1, HELD, 1100), true);
  CHECK_EQ(button_debounce(&s, BUTTON_COUNT, HELD, 9999), false);  // out of range
}

int main() {
  a_press_must_hold_steady_for_more_than_the_debounce_window();
  holding_the_button_fires_once();
  contact_bounce_restarts_the_window();
  release_is_not_a_press_and_the_next_press_fires_again();
  debounce_survives_millis_wraparound();
  buttons_debounce_independently();
  mode_names_round_trip_and_unknown_means_idle();
  presses_are_dropped_while_idle();
  a_press_is_taken_exactly_once();
  set_mode_reports_only_real_changes();
  any_mode_change_drops_a_queued_press();
  reasserting_the_same_mode_keeps_the_press();
  if (failures) {
    printf("%d failure(s)\n", failures);
    return 1;
  }
  printf("all button state tests passed\n");
  return 0;
}
