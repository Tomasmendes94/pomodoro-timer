#pragma once

#include <stddef.h>
#include <stdint.h>

// Non-blocking melodies on the passive buzzer, so the needle keeps moving
// while a sound plays.
namespace sound {

struct Note {
  uint16_t hz;  // 0 = silence
  uint16_t ms;
};

void begin();
void setQuiet(bool quiet);
void play(const Note *notes, size_t count);  // replaces whatever is playing
template <size_t N>
void play(const Note (&notes)[N]) { play(notes, N); }
void update();  // call often
bool busy();
void waitUntilDone();
void off();     // silence and release the pin (before deep sleep)

}  // namespace sound
