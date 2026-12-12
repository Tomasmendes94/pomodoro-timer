#include "knob.h"

#include <Arduino.h>

#include "pins.h"

namespace {

constexpr uint32_t DEBOUNCE_MS = 25;
constexpr uint32_t LONG_PRESS_MS = 700;
// A button "held" this long is treated as stuck (or not wired): ignored
// until it reads released again.
constexpr uint32_t STUCK_MS = 10000;

volatile int turns = 0;
volatile int8_t accumulated = 0;
volatile uint8_t lastAB = 0b11;

bool stablePressed = false;
bool lastRaw = false;
uint32_t rawChangedMs = 0;
uint32_t pressStartMs = 0;
bool longFired = false;
bool ignoreUntilRelease = false;
knob::Event pending = knob::Event::None;

// Turning the shaft makes A and B step through 11 -> 01 -> 00 -> 10 -> 11
// one way, and the reverse the other way. Each valid transition counts
// +1 or -1 (invalid ones, from contact bounce, count 0). The EC11 rests at
// 11 between clicks, so one click is 4 transitions.
void IRAM_ATTR onEdge() {
  static const int8_t TRANSITION[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  uint8_t ab = (digitalRead(ENCODER_A_PIN) << 1) | digitalRead(ENCODER_B_PIN);
  accumulated += TRANSITION[(lastAB << 2) | ab];
  lastAB = ab;
  if (ab == 0b11) {
    if (accumulated >= 3) turns++;
    else if (accumulated <= -3) turns--;
    accumulated = 0;
  }
}

}  // namespace

void knob::begin() {
  pinMode(ENCODER_A_PIN, INPUT_PULLUP);
  pinMode(ENCODER_B_PIN, INPUT_PULLUP);
  // GPIO 39 has no internal pull-up: it relies on the external resistor.
  pinMode(ENCODER_BUTTON_PIN, INPUT);
  lastAB = (digitalRead(ENCODER_A_PIN) << 1) | digitalRead(ENCODER_B_PIN);
  attachInterrupt(ENCODER_A_PIN, onEdge, CHANGE);
  attachInterrupt(ENCODER_B_PIN, onEdge, CHANGE);

  // A press that is already happening (the one that woke the board, or the
  // boot settings hold) must not count as a new press when released.
  stablePressed = lastRaw = rawPressed();
  ignoreUntilRelease = stablePressed;
  pressStartMs = rawChangedMs = millis();
}

void knob::update() {
  // Debounce: only accept a new button state once it has been steady for a
  // while. This also filters the tiny glitches GPIO 39 is known to get when
  // the ADC (battery reading) runs.
  uint32_t now = millis();
  bool raw = rawPressed();
  if (raw != lastRaw) {
    lastRaw = raw;
    rawChangedMs = now;
  }
  if (raw != stablePressed && now - rawChangedMs >= DEBOUNCE_MS) {
    stablePressed = raw;
    if (stablePressed) {
      pressStartMs = now;
      longFired = false;
    } else {
      if (!ignoreUntilRelease && !longFired) pending = Event::Press;
      ignoreUntilRelease = false;
    }
  }

  if (stablePressed && !ignoreUntilRelease) {
    uint32_t held = now - pressStartMs;
    if (held >= STUCK_MS) {
      ignoreUntilRelease = true;
    } else if (!longFired && held >= LONG_PRESS_MS) {
      longFired = true;
      pending = Event::LongPress;
    }
  }
}

int knob::takeTurns() {
  noInterrupts();
  int t = turns;
  turns = 0;
  interrupts();
  return t;
}

knob::Event knob::takeEvent() {
  Event e = pending;
  pending = Event::None;
  return e;
}

bool knob::rawPressed() {
  return digitalRead(ENCODER_BUTTON_PIN) == LOW;
}
