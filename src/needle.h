#pragma once

// X27.168 gauge stepper driven straight from four GPIO pins.
// Position is counted in partial steps of 1/3°. 0 is the anticlockwise hard
// stop; RANGE_STEPS is the far end of the ~315° sweep.
namespace needle {

constexpr int STEPS_PER_DEGREE = 3;
constexpr int RANGE_STEPS = 315 * STEPS_PER_DEGREE;

void begin();
// Blocking: drives past the full range into the hard stop, which becomes 0.
void home();
// After deep sleep the needle was parked at a known spot, so homing (and its
// buzz against the stop) can be skipped.
void restore(int position, int phase);

void moveTo(int position);  // non-blocking; clamped to 0..RANGE_STEPS
void update();              // call as often as possible
bool atTarget();
void release();             // all coils off

int position();
int phase();

}  // namespace needle
