#pragma once

// EC11 rotary encoder: two turn signals plus a push button.
namespace knob {

enum class Event { None, Press, LongPress };

void begin();
void update();     // call often: debounces the button
int takeTurns();   // detents turned since the last call (+ = one direction)
Event takeEvent();
bool rawPressed(); // button state right now, no debouncing

}  // namespace knob
