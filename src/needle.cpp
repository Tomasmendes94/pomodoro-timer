#include "needle.h"

#include <Arduino.h>

#include "pins.h"

namespace {

const int PINS[4] = {MOTOR_PIN_1, MOTOR_PIN_2, MOTOR_PIN_3, MOTOR_PIN_4};

// The X27.168 has two coils: motor pins 1-2 and 3-4. Stepping through these
// six patterns (bit 0 = pin 1 ... bit 3 = pin 4) turns the magnetic field in
// 60° steps, which moves the needle 1/3° each. Same sequence as the
// SwitecX25 library.
const uint8_t PATTERN[6] = {0x9, 0x1, 0x7, 0x6, 0xE, 0x8};

// Start slowly and speed up, or the motor skips steps.
constexpr uint32_t START_DELAY_US = 2500;
constexpr uint32_t MIN_DELAY_US = 700;
constexpr uint32_t RAMP_US_PER_STEP = 60;
constexpr uint32_t HOMING_DELAY_US = 1200;
constexpr int HOMING_EXTRA_STEPS = 60;
// The gears hold the needle in place, so the coils can be switched off
// shortly after a move to save battery.
constexpr uint32_t RELEASE_AFTER_MS = 300;

int currentPhase = 0;  // index into PATTERN
int pos = 0;
int target = 0;
int moved = 0;  // steps since the move started or changed direction
int lastDir = 0;
bool energized = false;
uint32_t lastStepUs = 0;
uint32_t lastMoveMs = 0;

void output(uint8_t bits) {
  for (int i = 0; i < 4; i++) {
    digitalWrite(PINS[i], (bits >> i) & 1);
  }
}

void stepOnce(int dir) {
  currentPhase = (currentPhase + dir + 6) % 6;
  output(PATTERN[currentPhase]);
  energized = true;
}

}  // namespace

void needle::begin() {
  for (int pin : PINS) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
}

void needle::home() {
  output(PATTERN[currentPhase]);
  delay(5);
  for (int i = 0; i < RANGE_STEPS + HOMING_EXTRA_STEPS; i++) {
    stepOnce(-1);
    delayMicroseconds(HOMING_DELAY_US);
  }
  pos = target = 0;
  moved = lastDir = 0;
  lastMoveMs = millis();
}

void needle::restore(int position, int phase) {
  pos = target = constrain(position, 0, RANGE_STEPS);
  currentPhase = phase % 6;
}

void needle::moveTo(int position) {
  target = constrain(position, 0, RANGE_STEPS);
}

void needle::update() {
  if (pos == target) {
    moved = 0;
    if (energized && millis() - lastMoveMs > RELEASE_AFTER_MS) {
      release();
    }
    return;
  }

  uint32_t now = micros();
  if (!energized) {
    // Re-apply the last pattern first, so the rotor is locked before moving.
    output(PATTERN[currentPhase]);
    energized = true;
    lastStepUs = now;
    return;
  }

  int dir = target > pos ? 1 : -1;
  if (dir != lastDir) {
    moved = 0;  // changing direction: ramp up again from slow
    lastDir = dir;
  }
  uint32_t ramp = min(moved, abs(target - pos));  // speed up, then slow down near the target
  uint32_t delayUs = max(MIN_DELAY_US, START_DELAY_US - min(START_DELAY_US, ramp * RAMP_US_PER_STEP));
  if (now - lastStepUs < delayUs) return;

  lastStepUs = now;
  stepOnce(dir);
  pos += dir;
  moved++;
  lastMoveMs = millis();
}

bool needle::atTarget() {
  return pos == target;
}

void needle::release() {
  output(0);
  energized = false;
}

int needle::position() {
  return pos;
}

int needle::phase() {
  return currentPhase;
}
